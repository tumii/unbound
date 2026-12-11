# PLAN-remote-catch-up-b: remote rounds leave the muzzle and catch up on the warp

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (section 1 "Remote presentation", section 3 S5: "remote rounds warped from the muzzle, with rounds whose path comes near the local player and fast bullets exempt") plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md (row 6). Developer rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth; the truth is with the server; remotes are NOT rewound and never shown in the past (no lag compensation of other players)." Developer decision S5 = go (warp from the muzzle with the threat and bullet exemptions; the per-tick event flush lands with `wire-bump`).
Concept sources: guidance/unbound - netcode.csv rows "hit-dection,based on uncertainties; preliminary by client but ground-truth is the server's state" and "movement,no instantanious movement (warping) possible due to approach". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part b of two. It needs `PLAN-remote-catch-up-a.md` merged first: `catchUpWindow`, `presentedAge`, `RemoteExplosionFeed::presented`, `firstAgentContact`, the contact targets and the hide rule come from there.

## Goal

At 200 ms RTT a remote disc first appears 15-28 m from its shooter, a mid-path pop on every remote shot. After this plan a remote round that cannot reach you is drawn from the shooter's muzzle and flies its true path on the same quadratic warp as blasts, fast at first, in sync with its true position within at most 250 ms; its blast is drawn when the drawn round reaches it. Rounds whose path comes near you, bullets and rail slugs are drawn at their true position, so nothing that can hit or push you is ever shown late. Sounds stay at the true time, and recordings keep the truth.

## Scope

- In:
  1. `CatchUpClock` and `presentedTick` (client/catch_up_clock.hpp): one round's presentation clock, and `RoundClock` (projectile id + clock).
  2. `RemoteProjectileReconstructor::presentedProjectiles()`: the drawn rounds. A warped round is drawn from its fire-tick state (the muzzle) along its true stepped states at the presented tick `fire tick + presentedAge(lag, now - first_shown)`; `projectiles()` stays the truth list of part a.
  3. Exempt and drawn at truth: bullets (`weapon::isBullet(body)`), beam rounds (`isBeamProjectile(body)`), rounds first shown more than 1 s late, and threats: any round whose true path (past catch-up states and a look-ahead to now + W) passes within `threatExemptRadius(weapon)` = max(8 m, blast radius + 2 m) of the local player's body. A warped round that becomes a threat while warping snaps to truth.
  4. Ends on the drawn path: a warped round is drawn until its presented tick reaches its end (truth hit a solid, lifetime, settle, a predicted agent contact, or the server's `k_despawn`/`k_explosion` tick), then listed once at its end state with `should_despawn` and dropped. A round hidden on a predicted contact (part a) also ends where its drawn path meets a drawn agent, if earlier. When it is shown again (part a's timeout), it reappears at truth.
  5. `clocks()` and `RemoteExplosionFeed::presented(now, clocks)`: a warped round's blast (led or the server's) is not drawn before the drawn round reaches the blast's tick; from then on it plays from its first frame on its own catch-up clock (part a's rule, first shown at that moment).
  6. Sounds unchanged: detonation, bounce and blast sounds play at the true time (part a's leads), so a remote blast sound is never delayed; it may lead its drawn flash by the remaining warp offset.
  7. Session: the round ledger and the published view get `presentedProjectiles()`; the recording gets `projectiles()`; explosions are presented with the reconstructor's clocks.
- Out (non-goals and follow-ups):
  - Flushing fire and blast events every tick (S5 A): plan `wire-bump`.
  - Warping own rounds, remote agents, flags or deployables; any lag compensation or rewind of remotes (S4 is no).
  - Delaying sounds to the drawn path (the developer keeps sounds at truth).
  - Changing the replay, the kill-cam or `backfillRounds`: they read the recorded truth.
  - Remote rounds in the prediction (S7): reads `projectiles()` (truth), unaffected.

## Current state

After part a (read on main at 95f4393 plus PLAN-remote-catch-up-a; line numbers shift with the plans that land first, anchor on names):

- `RemoteProjectileReconstructor` (src/unbound/client/remote_projectile_reconstructor.hpp/.cpp): `ingest` seeds a round one tick before its fire tick (remote_projectile_reconstructor.cpp:24-56); `step` stores contact targets, catches every round up to `now_tick` (:128-179 on main), hides it on a predicted agent contact, reports `bounces()`, `detonations()`, `leadableDetonations()`, `unseenEnded()` and rebuilds `projectiles()` (:181-187), every published round being its stepped state. A published non-beam round is erased when its `k_despawn`/`k_explosion` arrives (:85-86); an unpublished one is stepped to min(event tick, now) and listed in `unseenEnded()` (:82-84, :173-177).
- `RemoteExplosionFeed::presented(now)` draws every blast on its own catch-up clock (part a).
- `catchUpWindow` and `presentedAge` (client/catch_up_clock.hpp, part a).
- Session (client_session.cpp): `observe_rounds` (:535-545 on main) feeds the round ledger the reconstructor's rounds plus the predicted own rounds after every predict step (:1194) and the publish-block step (:1267). The publish block builds `render_world.projectiles` from `projectiles()` plus `own_shots` (:1281-1286), records `render_world` (`replay.clientWorld`, :1288), sets `render_world.explosions = remote_explosions.presented(client->tick())` (part a) and publishes with `setWorld` (:1290). After `setWorld`, `render_world` feeds `collectSoundScene` (:1315-1318), whose flyby loops read each free round's position (session/sound_feed.cpp:101-112).
- Renderers seed a first-seen round's trail back from `live.prev_position` by its age `world tick - spawn.spawn_timestamp`, up to the round kind's trail window (render/renderer3d_impl.cpp:1271-1293, render/renderer2d_impl.cpp:435). The round ledger takes a round's muzzle from `spawn.origin` and its spawn tick from the first observed `spawn_timestamp` (session/round_ledger.hpp:24-40, round_ledger.cpp:21).
- Bodies: `weapon::isBullet` is true for `k_bullet_light` and `k_bullet_heavy` (unbound/common/weapon/projectile_type.hpp:37); `isBeamProjectile` only for the rail slug (unbound/common/weapon/projectile_properties.hpp:91). Blast radii (`weapon::Explosion::radius`, unbound/common/weapon/explosion.hpp:36-115): 2 m (rubber grenades), 3 m (imploders), 4.5 m (discs), 6 m (grenade launchers, thumper, grenades), 12 m (mortar). Suit capsules are about 2 m tall (`suitCapsule`, unbound/kinematics/suit.hpp:56).
- Verifier costs of the muzzle warp (analysis #6a): (a) moving detonations to the drawn tick would delay the blast sound; (b) the hide must be judged on the drawn path; (c) a warped disc could still be drawn metres away when its blast pushes you. This plan keeps sounds at truth (a), ends the drawn path at drawn agents (b), and exempts every round whose blast can reach you (c).
- STATUS docs/status/network.md:6 and :10 (the orchestrator updates them at landing).
- No `docs/issues/` file covers this; none is closed.

## Design

Modules: `client` (catch_up_clock, remote_projectile_reconstructor, remote_explosion_feed), `session` (client_session.cpp, client_session.hpp doc). New target edges: `//src/unbound/client:remote_projectile_reconstructor` -> `:catch_up_clock`; it already depends on `//unbound/common:weapon` (the `weapon::Explosion` extension) and `:extension`. No new package edge, no include cycle.

Threads: the client session thread only.

No config key, binding, wire, map, snapshot or kernel change.

### 1. The round clock

`CatchUpClock{origin, first_shown}` maps the client's present to the tick something is drawn at: `presentedTick(c, now) = origin + presentedAge(first_shown - origin, now - first_shown)`. A clock with `origin == first_shown` is the identity (`presentedTick == now`): that is how a round snaps to truth.

### 2. Which rounds warp

At the first `step()` after a round's `k_fire`, after its catch-up, the round gets the clock `{origin = its fire tick, first_shown = now_tick}` when all hold:
- its body is neither a bullet nor a beam;
- `lag = now_tick - fire tick` is in (0, k_catch_up_max_lag];
- it is not a threat.

Threat test. `L` is the agent of `agents` whose id is the reconstructor's local agent id; none (dead, spectating): no round is a threat. `c(t)` is L's capsule centre at tick t: the centre of L's contact target stored for t (part a) when there is one and t ≤ now_tick, else L's present centre `body.position + (0, 0, h / 2)` plus `body.velocity · max(t - now_tick, 0)`. The round is a threat when `|p(t) - c(t)| <= threatExemptRadius(weapon)` for any known true position p(t) with t in [fire tick, now_tick + W], `W = catchUpWindow(lag)`: its catch-up states, then a look-ahead that steps a copy of its state on with `stepProjectile` (same map, solids and patches) for each tick up to now_tick + W while the copy has not ended. The look-ahead positions are kept with the round. A round without a clock is drawn at truth, exactly as part a draws it.

While a warped round's warp runs (`now_tick - first_shown < W`, clock not identity), every later `step()` tests its current true position and its look-ahead positions for ticks in (now_tick, first_shown + W] against `c(t)` extrapolated from L's present body. A threat sets its clock to the identity: from that step it is drawn at truth (a forward jump of the remaining offset, accepted: a round that can reach you is never drawn late).

Why max(8 m, blast + 2 m): 6 m is the largest common blast reach (grenade launchers, thumper, grenades); 2 m covers half the tallest capsule (about 1 m: a blast's push and damage fall off with the distance to `body.position`, the capsule's foot, src/unbound/physics/explosion.cpp:90-91, while the test measures to the capsule centre, half a height above) and 1 m for the linear extrapolation of your body over at most 250 ms (the per-step re-test below snaps a round when you change course by more). So any round whose body or blast can reach you while it would be drawn late is drawn at truth. The mortar (12 m blast) gets 14 m.

### 3. Drawing a warped round

- History: a warped round keeps its true stepped states by tick, from its fire tick on, and drops states older than its current presented tick after each step. At most (lag + W) / 10 ms + 1 states (126 at the 1 s cap, about 50 at 200 ms RTT).
- Each `step()`: `S` = the largest whole tick ≤ `presentedTick(clock, now_tick)`, at least the fire tick. The drawn state is the true state at S with:
  - `prev_position` = the position this round was drawn at by the latest earlier step() call with a smaller now_tick (on its first drawing: the state's own `prev_position`, the muzzle), so the renderer's sub-tick blend spans a multi-tick warp step;
  - `spawn.spawn_timestamp` = now_tick - (S - fire tick), so its drawn age is its presented age and the renderer seeds no trail behind the muzzle;
  - when its motion is `k_attached`, carried with the call's `agents` (`carryAttachedProjectiles`), so it rides the agent where it is now.
- End tick `E`: the earliest of the round's contact tick (while hidden), the tick of its last true state when the truth ended (solid, lifetime, settled-mine linger, a deferred end), and the tick of a received `k_despawn`/`k_explosion`. When `S >= E` the round is drawn once at its end state (the contact state for a contact, else its true state at E, or its last true state if E is later) with `should_despawn` set, then no more.
- Drawn-path contact: while the round is hidden (part a), each step also tests `firstAgentContact(q, S, targets of now_tick)`, where `q` is the true state at S with `live.prev_position` set to the drawn `prev_position` (the spawn, its `spawn_timestamp` included, is the true one, not the remapped copy, so the owner grace and `contactRule` see the true age); a contact draws it once at that point with `should_despawn` and ends its drawing. A warped round that is not hidden is not tested against the drawn agents: its truth missed them, and a drawn round can visually cross a drawn remote whom the truth passed at another tick (accepted: remotes are drawn at their predicted present, the warped round behind it).
- Shown again (part a's timeout or a `k_attach`): its clock becomes the identity and its drawing resumes at truth.
- Truth versus drawing: when a warped round's truth ends (erased by an event, removed at a solid, lifetime or linger), it leaves `projectiles()` as in part a but stays tracked, without stepping or reports, until its drawing ends. A `k_despawn`/`k_explosion` for such a round lowers E; a `k_attach` is ignored. A warped round is never listed in `unseenEnded()`: it is drawn from the muzzle instead.
- Reports stay at truth: `bounces()`, `detonations()` and `leadableDetonations()` are reported on the step the truth reaches them, so the session's sound leads are not delayed.
- Accepted residuals: a warped round leaves from its `k_fire` position, where the shooter's gun was at the fire tick; remote agents are drawn at their predicted present, so from a fast shooter the round starts up to (shooter speed x lag) behind the drawn shooter, about 15 m for a 60 m/s shooter at a 250 ms lag. A round with part a's held sticky contact ends its drawing at the contact like any hidden round and is drawn at truth once shown again.

### 4. Blasts on the round's clock (client/remote_explosion_feed)

`clocks()` lists `{projectile id, clock}` of every tracked warped round (still drawn or snapped), in tracked order. `presented(now, clocks)`: first every held explosion whose projectile id is in `clocks` takes that clock as its bound clock (replacing an earlier one; an explosion keeps its last bound clock after its round is gone). An explosion that was never returned yet and whose bound clock has `presentedTick(bound, now) <` its true stamp is omitted, and its `first_shown` stays unset. Every other explosion follows part a's rule unchanged: its `first_shown` is the first call that returns it, and it is drawn at `presentedAge(first_shown - stamp, now - first_shown)`. So a led or server blast of a warped round appears when its drawn round reaches the blast's tick, at age 0, and catches up on its own window. A blast bound to a snapped (identity) clock, or arriving after its round's warp ended, behaves exactly as in part a: it still plays from its first frame. (Drawing it at `presentedTick(bound, now) - stamp` instead would show a hidden round's server blast, which arrives about a round trip after the drawn round reached it, with most of its animation gone: the defect part a removes.)

Ordering in the stream guarantees the clock exists in time: a round's `k_fire` precedes its `k_explosion` on the ordered reliable stream, the first step after ingest sets the clock, and `presented` runs after the steps of the same iteration.

### 5. Session wiring (session/client_session.cpp)

- `observe_rounds`: `observed.projectiles = remote_reconstructor.presentedProjectiles()` plus the own rounds.
- Publish block: `render_world.projectiles` = `projectiles()` plus `own_shots` (truth) for `replay.clientWorld`; then `render_world.projectiles` = `presentedProjectiles()` plus `own_shots`, and `render_world.explosions = remote_explosions.presented(client->tick(), remote_reconstructor.clocks())`, then `setWorld`. The sound scene after `setWorld` therefore takes flyby loops from the drawn rounds (exempt rounds, the only ones that come near you, are drawn at truth).
- `add_unseen_rounds` and `lead_detonations` unchanged.
- Comments at the publish block and the reconstructor declaration, and the runClientThread doc's recording sentence: the recording holds the true rounds and blasts; the view, the round ledger and the sound scene the drawn ones.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_threat_exempt_radius` | 8000 mm | developer S5 ("rounds whose path comes near you exempt", about 8 m) with the derivation in Design 2 | client/remote_projectile_reconstructor.hpp |
| `k_threat_blast_margin` | 2000 mm | engineering: half a capsule plus 1 m extrapolation slack (Design 2) | client/remote_projectile_reconstructor.hpp |
| warp window, max lag | catchUpWindow, 1 s | part a | client/catch_up_clock.hpp |
| exempt bodies | bullets, beam | developer S5 ("fast bullets"), rail slug as a beam | `isBullet`, `isBeamProjectile` |

### Public API sketch

src/unbound/client/catch_up_clock.hpp (additions):

```cpp
/// \brief A presentation clock: what is shown at `first_shown` is what happened at `origin`, and
///   the shown time catches up with the present on presentedAge's curve.
/// \detail origin == first_shown is the identity clock (shown at the present).
struct CatchUpClock {
    TickPoint origin = tickFromNanos(0);
    TickPoint first_shown = tickFromNanos(0);
};

/// \brief The time shown at `now`: origin + presentedAge(first_shown - origin, now - first_shown).
/// \detail Equals `origin` at now == first_shown when 0 < first_shown - origin <= k_catch_up_max_lag,
///   equals `now` from first_shown + catchUpWindow(first_shown - origin) on, and for the identity
///   clock, a lag above k_catch_up_max_lag or now < first_shown, equals `now`. Never after `now`;
///   non-decreasing in `now`. Pure.
[[nodiscard]] TickPoint presentedTick(CatchUpClock const& clock, TickPoint now);

/// \brief One remote round's presentation clock, by its projectile id.
struct RoundClock {
    std::uint64_t projectile_id = 0;
    CatchUpClock clock;
};
```

src/unbound/client/remote_projectile_reconstructor.hpp (additions and changed docs):

```cpp
/// \brief The least distance between a remote round's true path and the local agent's body for
///   it to be drawn late (warped); see threatExemptRadius.
inline constexpr MilliMeterF64 k_threat_exempt_radius = 8'000.0 * mm;
/// \brief What a round's blast radius is grown by for the threat test (threatExemptRadius).
inline constexpr MilliMeterF64 k_threat_blast_margin = 2'000.0 * mm;

/// \brief The threat radius of a round of weapon `w`: max(k_threat_exempt_radius, its
///   weapon::Explosion radius + k_threat_blast_margin), or k_threat_exempt_radius when `w` has no
///   weapon::Explosion. Pure.
[[nodiscard]] MilliMeterF64 threatExemptRadius(weapon::WeaponType w);

class RemoteProjectileReconstructor {
   public:
    /// (step doc gains)
    /// \detail Warp: in the first step() after its k_fire, after its catch-up, a round gets the
    ///   clock {its fire tick, now_tick} unless its body is a bullet (weapon::isBullet) or a beam
    ///   (isBeamProjectile), now_tick - fire tick is not in (0, k_catch_up_max_lag], or it is a
    ///   threat: some known true position p(t), t in [fire tick, now_tick + W] with W =
    ///   catchUpWindow(now_tick - fire tick) (its catch-up states and a stepProjectile look-ahead
    ///   of a copy to now_tick + W while the copy has not ended), lies within
    ///   threatExemptRadius(weapon) of the local agent's capsule centre at t: from the contact
    ///   targets stored for t when t <= now_tick and stored, else the centre of the local agent in
    ///   `agents` moved by its body velocity times max(t - now_tick, 0). No local agent in
    ///   `agents`: no threat. While now_tick - first_shown < W, each later call repeats the test
    ///   for its current true position and its look-ahead positions after now_tick (centre
    ///   extrapolated from the present body); a threat makes its clock the identity
    ///   {first_shown, first_shown}.
    /// \detail Drawing: presentedProjectiles() lists every tracked round that is still drawn. A
    ///   round without a clock is listed exactly as in projectiles() (and only while it is
    ///   there). A warped round is listed at its true state at S, the largest whole tick <=
    ///   presentedTick(clock, now_tick) and >= its fire tick, with prev_position the position it
    ///   was listed at by the latest earlier call with a smaller now_tick (its state's own
    ///   prev_position on its first listing), spawn.spawn_timestamp = now_tick - (S - fire tick),
    ///   and, when k_attached, carried with `agents`.
    /// \detail End of drawing: E is the earliest of its contact tick (while hidden), the tick of
    ///   its last true state once its truth ended (solid, lifetime, settled-mine linger, deferred
    ///   end), and the tick of a received k_despawn or k_explosion. The first call with S >= E
    ///   lists it once at its end state with should_despawn true (its contact state for a
    ///   contact, else its true state at E or its last true state when E is later); later calls
    ///   do not list it. While hidden, it also ends where its drawn path meets a target of
    ///   now_tick: firstAgentContact(q, S, targets of now_tick) with q its true state at S whose
    ///   prev_position is the drawn prev_position (spawn, spawn_timestamp included, unchanged);
    ///   listed once there with should_despawn true. A warped round that is not hidden is never
    ///   tested against the drawn agents. Shown again (timeout or k_attach): its clock becomes the
    ///   identity and it is listed at its true state again.
    /// \detail A warped round whose truth ended leaves projectiles() as before but stays tracked
    ///   (no stepping, no reports) until its drawing ended; a k_despawn or k_explosion for it can
    ///   only move E earlier, a k_attach is ignored. A warped round is never listed in
    ///   unseenEnded(). bounces(), detonations() and leadableDetonations() are reported at the
    ///   true tick, whatever is drawn.
    void step(/* unchanged signature */);

    /// \brief The rounds as drawn at the last step()'s now_tick (see step()): at the muzzle and
    ///   behind their true state while warped, at truth otherwise. Empty before the first step()
    ///   and after reset().
    [[nodiscard]] std::vector<ProjectileState> const& presentedProjectiles() const;

    /// \brief The clock of every tracked round that got one (warped, or snapped to the identity),
    ///   in tracked order, as of the last step(); for RemoteExplosionFeed::presented.
    [[nodiscard]] std::vector<RoundClock> const& clocks() const;

    /// (projectiles() doc becomes) "The true remote rounds of the last step(): what the
    ///   recording keeps. The drawn ones are presentedProjectiles()."
};
```

src/unbound/client/remote_explosion_feed.hpp (part a's `presented` gains a parameter):

```cpp
    /// \brief The held explosions as drawn at `now` (part a's rule), where an explosion of a
    ///   warped round waits until its round is drawn at the explosion's tick.
    /// \detail First, every held explosion whose projectile_id appears in `clocks` takes that
    ///   entry's clock as its bound clock (replacing an earlier one; it keeps its last bound clock
    ///   when its id no longer appears). An explosion that no call has returned yet and whose
    ///   bound clock gives `presentedTick(bound, now) <` its true spawn_timestamp is omitted
    ///   (it is not first shown by this call). Every other explosion is returned by part a's
    ///   rule: `first_shown` is `now` of the first call that returns it, and its spawn_timestamp
    ///   is `now - presentedAge(first_shown - true stamp, now - first_shown)`. So a bound
    ///   explosion is first returned at age 0 on the first call at which its round's presented
    ///   tick has reached it, and at its true age from first_shown + catchUpWindow(lag) on; an
    ///   explosion bound to an identity clock, or never bound, behaves exactly as without
    ///   `clocks`. Order: explosions() order, omitted ones skipped. Empty `clocks`: part a's
    ///   behaviour.
    [[nodiscard]] std::vector<Explosion> presented(TickPoint now,
                                                   std::span<RoundClock const> clocks = {});
```

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` on main at 95f4393:

| Header | Target | rdeps |
|---|---|---|
| src/unbound/client/remote_projectile_reconstructor.hpp | //src/unbound/client:remote_projectile_reconstructor | 16 |
| src/unbound/client/remote_explosion_feed.hpp | //src/unbound/client:remote_explosion_feed | 11 (55 after `own-shot-feedback` makes `session:sound_feed`, itself at 55 rdeps, include it) |
| src/unbound/client/catch_up_clock.hpp | //src/unbound/client:catch_up_clock (part a) | the two above plus their tests |
| src/unbound/session/client_session.hpp (doc only) | //src/unbound/session:client_session | 9 |

No tree-wide header. The feed header edit is its own commit (step 2).
Expected size: 8 production files (catch_up_clock.hpp, remote_projectile_reconstructor.hpp/.cpp, remote_explosion_feed.hpp/.cpp, client/BUILD.bazel, client_session.cpp, client_session.hpp). Two modules. About 80-110 coder turns.

### Derived data

- Kernel identity hash: unchanged (nothing under src/unbound/physics/ or unbound/ changes).
- Wire, game version, snapshot format: unchanged.
- Recordings: format and content unchanged from part a: `replay.clientWorld` gets `projectiles()` (truth) and the feed's true stamps. Replay goldens, `backfillRounds` and the kill-cam: unchanged.
- Relation tests and tuning tables: none touched.

## Acceptance criteria

1. `presentedTick` equals `origin` at `now == first_shown` for a lag in (0, 1 s], equals `now` from `first_shown + catchUpWindow(lag)` on, is the identity for `origin == first_shown`, never exceeds `now`, and is non-decreasing.
2. `threatExemptRadius` is 8 m for a weapon without an explosion and for blasts up to 6 m, and 14 m for the mortar (12 m blast).
3. A non-bullet, non-beam remote round first stepped `lag` in (0, 1 s] after its fire tick, never within its threat radius of the local agent, is first listed in `presentedProjectiles()` at its fire-tick state (the muzzle) with drawn age 0, is listed at its true state at every step from `first_shown + catchUpWindow(lag)` on, and its drawn position never jumps backwards along its path.
4. A bullet, a rail slug, a round first stepped more than 1 s late, and a round whose true path (past or look-ahead) comes within its threat radius of the local agent are listed in `presentedProjectiles()` exactly as in `projectiles()`. A warped round that becomes a threat is listed at truth from that step on.
5. A warped round's `k_despawn`/`k_explosion`, solid hit or lifetime end removes it from `projectiles()` as in part a, and from `presentedProjectiles()` only after the step whose presented tick reaches the end tick, where it is listed once with `should_despawn`.
6. A warped round hidden on a predicted contact is drawn no further than its contact tick, and stops earlier where its drawn path meets an agent of the current step; shown again, it is listed at truth.
7. `detonations()`, `leadableDetonations()` and `bounces()` of a warped round are reported on the step its truth reaches them (not delayed by the warp); a warped round never appears in `unseenEnded()`.
8. `clocks()` lists every tracked warped round; `RemoteExplosionFeed::presented(now, clocks)` omits a not yet shown bound blast while its round's presented tick is before the blast's tick, then returns it at age 0 and at its true age from its own first_shown + catchUpWindow(first_shown - stamp) on; a blast bound to an identity clock, or whose round has no clock, behaves as in part a (age 0 when first shown late).
9. In client_session.cpp, `replay.clientWorld` gets `projectiles()` and the true explosion stamps; the round ledger, `setWorld` and the sound scene get `presentedProjectiles()` and `presented(client->tick(), clocks())`.
10. No file under src/unbound/physics/, unbound/, src/unbound/net/ or src/unbound/sync/ changes; part a's tests and the existing reconstructor, feed and session tests pass unchanged.
11. `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`presentedTick`: identity clock; lag inside the window at first_shown, inside the window, at the window end and after; lag just above `k_catch_up_max_lag`; `now < first_shown`. Assert the criterion 1 properties; do not pin curve values.

`threatExemptRadius`: a weapon with no explosion, a disc, a grenade launcher, the mortar (properties of criterion 2 written with the named constants and `weapon::Explosion::radius`).

`RemoteProjectileReconstructor` (remote_projectile_reconstructor_test.cc; the local agent is the reconstructor's `local_agent_id` passed in `agents`): a disc fired 20 ticks before the first step, far from the local agent: first drawn at its fire-tick state, drawn tick advancing faster than now and never backwards, drawn equal to truth from the window end on; `projectiles()` unchanged by drawing (equal to part a's output for the same inputs). A bullet and a rail slug: drawn equal to truth. A first step 1.5 s after the fire tick: drawn equal to truth. A disc fired at the local agent from 30 m: drawn equal to truth. A disc whose look-ahead passes 5 m from the local agent: drawn equal to truth; a disc that passes 20 m away: warped. A warped round toward which the local agent then runs (its velocity pointing at the path): snapped to truth on that step. A `k_explosion` while the drawn tick is behind its tick: gone from `projectiles()` at once, drawn until the drawn tick reaches it, listed once with `should_despawn`, then gone; `detonations()`/`leadableDetonations()` entries on the step truth reached the wall. A hidden round (agent on its path, part a): drawn no further than the contact; with the agent moved to cross the drawn path earlier, ended there. Timeout un-hide: drawn at truth. A sticky round attached by `k_attach`: drawn riding the agent's current position. `clocks()` contents for warped and snapped rounds; empty after `reset()`. A warped round's truth ending before its first drawing: not in `unseenEnded()`.

`RemoteExplosionFeed::presented(now, clocks)`: a blast whose id has a clock with the presented tick before its stamp: omitted; on the first call where the presented tick has reached the stamp: returned at age 0, then at its true age from first_shown + catchUpWindow(first_shown - stamp) on; a blast first returned and then given a clock whose presented tick is before its stamp: still returned (only a not yet shown blast waits); the bound clock kept after its id leaves `clocks`; a blast bound to an identity clock and first presented 150 ms after its stamp: age 0 on that call (part a's warp, not its true age); a blast whose id is not in `clocks`: part a's behaviour; `explosions()` unchanged.

Smoke (new test in src/unbound/client/, the `GameServer` pattern of part a's smoke): a remote shooter fires a disc at a wall 30 m away; the local agent stands 40 m to the side (outside the threat radius). Events reach a reconstructor and a feed 20 ticks late; the reconstructor is stepped each tick with the server's agents. Assert: the first `presentedProjectiles()` entry for the disc is at its fire-tick state; the step that reports its detonation in `detonations()` comes before the step that first draws its blast in `presented(now, clocks())`; the blast is first drawn on the step the disc is listed with `should_despawn` in `presentedProjectiles()`, at age 0; from that step plus catchUpWindow(that step's tick - the blast's true tick) on, the blast's drawn age equals its true age. Repeat with the local agent 3 m from the wall: the disc is drawn at truth throughout.

Must not be tested: the threat constants' values beyond criterion 2, curve values, history sizes, the exact step a look-ahead threat appears beyond the documented rule.

## Playtest steps

Setup as part a: machine A `./play --host` on a map with walls and open ground (host config `bots = 2`, `game_mode = tdm`); machine B `./play --connect <A's IP>` with `sudo tc qdisc add dev <iface> root netem delay 50ms` (100 ms round trip) or `delay 100ms` (200 ms), removed with `sudo tc qdisc del dev <iface> root`.

- P-NET-76 Remote rounds leave the muzzle (B at 100 and 200 ms RTT). B stands 30-60 m to the side of A's line of fire. A, standing still, fires the disc launcher, a grenade launcher and the mortar at a wall and across open ground, then repeats while jetting fast across B's view, then fires discs and grenades straight at B, then the chaingun and the railgun across B's view. Correct: every disc, shell and mortar round crossing B's view from a standing A starts at A's gun, moves fast for its first quarter second and then at its normal speed, and its blast appears when it reaches the wall or the ground; the blast sound may come a moment before the flash (accepted). Rounds fired at B appear on their way at once (not from the gun) and hit or pass where they really are. Chaingun tracers and the rail beam look as before. From a jetting A a round starts where A's gun was when A fired, which can be a few metres behind A as drawn (accepted). Wrong: a disc from a standing A that pops into existence metres from A's gun; a blast that starts already large or half faded; a blast that appears before its round arrives; a round fired at B that is still far away when its blast knocks B. Over-corrected: rounds crossing B's view that crawl, lag behind for more than a second, or stop and jump.

Amends P-NET-35: its rewind comparison holds for where every round ends; on rewind a round crossing B's view first appears mid-flight (the recording keeps the true rounds).

## Sequencing

1. `CatchUpClock`, `presentedTick`, `RoundClock` in catch_up_clock.hpp.
2. `RemoteExplosionFeed::presented(now, clocks)` and the class doc (its own commit: the feed header has about 55 dependents).
3. Reconstructor: constants, `threatExemptRadius`, clocks, history, look-ahead and threat tests, drawing, end and drawn-path contact rules, `presentedProjectiles()`, `clocks()`, the `:catch_up_clock` dep.
4. client_session.cpp wiring and the comment and doc updates in client_session.cpp/.hpp.

Step 2 needs 1; 3 needs 1; 4 needs 2 and 3. Runs after part a is merged, alone (client_session.cpp is shared with every netcode plan).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed (the threat radius is derived from table radii and suit sizes cited above); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede or amend.
- [x] Playtest and issue IDs are free or exist (PLAYTEST.md ends at P-NET-50; the uncommitted plans hold 51-54 and 56-73; part a takes 74-75, this part 76; the orchestrator renumbers on a clash); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the feed header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no change to `stepWorld`, fixed-point state or time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
