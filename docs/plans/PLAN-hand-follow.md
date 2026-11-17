# PLAN-hand-follow: the hands move to a new hold instead of jumping

Status: ready
Pair: high
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (pose continuity, VF-12 part 3: hands and held guns)
Concept sources: none (presentation only; `guidance/` has no row for hand poses, no deviation file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A switch that interrupts another makes the drawn hands jump: in 48 of 60 measured two-switch sequences on the medium a wrist moves 60 to 460 mm within one millisecond (a plain switch never more than 40 mm), and a hand turns up to 160 degrees at once.
The jumps come from several rules of `humanArmPoses` (the hand lets go at the new stamp, a returning gun crosses its hand-over, a put-away ends while the gun came back unheld), so the fix is not one more rule but the solver the developer decided on (runway decision 17): a follower that draws each hand at its authored target plus an offset. The offset absorbs every jump and then runs out, so a hand moves to its new hold; while nothing jumps, the hand is exactly where the animation puts it.

## Scope

- In: a per-agent, presentation-only hand follower (`animation/hand_follow`), resolved once per drawn agent per frame beside the utility arm's follower.
- In: `BodyMotion::hand_follow`, the two hands' offsets, applied by `humanArmPoses` to the hand targets before the arms are solved.
- Out: the rules of `humanArmPoses` themselves (which gun a hand goes for, and when): unchanged. The guns' own paths. The utility arm's follower. The first-person hands are the same drawn hands (no separate path).
- Out: hands on the speed lance, the raised buckler and the melee swing (not followed: those arms are posed outside the hold targets).
- Out: ISSUE 26-10-19-00 (the hand carry's box jumps at an interrupted put-away): the gun still jumps; the hand now moves after it.

## Current state

- `src/unbound/animation/human_arm_pose.hpp/.cpp` `humanArmPoses(state, aim, now, motion, presentation)`: builds `detail::HoldTargets` (each hand a `detail::HandTarget{palm, forward, up, grip}`, `animation/human_arm_types.hpp`), runs the switch, side-arm, carry and reload rules on them, then `detail::solvedHoldArms(state, torso, targets, left_hint, ready_elbow_share)`; after that the buckler and melee branches replace the left arm; the speed lance returns before any of it.
- `src/unbound/animation/hand_target.hpp`: `palmCenter(suit, arm)`.
- `src/unbound/animation/body_motion.hpp`: `BodyMotion::utility_arm` is the precedent: an optional override "set by the renderer from `heldArmFollow`, never by `bodyMotionTarget`, `approachBodyMotion` or `resolveBodyMotion`"; `torsoSkeletonPose` ignores it.
- `src/unbound/animation/arm_follow.hpp/.cpp`: the utility arm's follower (`ArmFollowHold`, `resolveArmFollow`, `heldArmFollow`, `pruneArmFollowHold`), the shape this plan copies.
- `src/unbound/render/renderer3d_impl.cpp`: `resolveArmFollows(s)` (ego with `egoAim`, `egoMotion`; each agent with `agentAim`, `motionOf`; `now = tickFromNanos(s.pose_ns)`), `motionOf(agent_id)` sets `motion.utility_arm` from `heldArmFollow`; the hold is pruned once per frame.
- `state.live.slots.switched_at` (optional `TickPoint`) and `slots.current` are the switch stamp; `humanArmPoses` requires `now >= *switched_at`.

## Design

Modules: `src/unbound/animation` (new leaf pair `hand_follow.hpp/.cpp`, target `:hand_follow`; one field in `body_motion.hpp`; the application in `human_arm_pose.cpp`) and `src/unbound/render` (`renderer3d_impl.cpp`). `:hand_follow` depends on `:human_arm` (the target of `human_arm_pose.hpp` and `hand_target.hpp`), `:body_motion`, `:skeleton_frame` and the state targets `:arm_follow` lists; nothing depends on it but the renderer. No sim, wire, config or key change.

**Authored hands.** `A(t)` is `humanArmPoses(state, aim, t, m0, presentation)` with `m0 = motion` whose `hand_follow` is cleared, each hand read in the chest frame `C` of `torsoSkeletonPose(state, aim.frame, m0)`: its palm centre (`palmCenter`, components along `C.right`, `C.forward`, `C.up` relative to `C.origin`, mm) and its frame (`cross(hand_forward, hand_up)`, `hand_forward`, `hand_up` as components in `C`). Reading in the chest frame makes a turn of the view or a body motion move the drawn hand rigidly with its target.

**Offset.** Per hand: a palm offset `o` (mm, chest frame) and a rotation offset `Q` (a rotation in the chest frame). The drawn hand is palm `A.palm + o`, frame `Q * A.frame`.

**One resolve at `now`** (elapsed `dt` since the entry's last resolve):
1. Stamp: when `state.live.slots.switched_at` differs from the one the entry saw, the drawn hand stays where it was: with `S = A(switched_at)` and `P` the entry's stored authored hand, `o += P.palm - S.palm` and `Q = Q * P.frame * inverse(S.frame)`; the sub-steps start at `switched_at`. Otherwise they start at the entry's last time.
2. Sub-steps of at most `k_hand_follow_substep_ns` (1 ms) up to `now`: for the authored palm step `d` over a sub-step of `h` ms, when `|d| > k_hand_follow_jump_mm_per_ms * h`, `o -= d * (1 - k_hand_follow_jump_mm_per_ms * h / |d|)`; for the authored turn `R = B.frame * inverse(A.frame)` of angle `a`, when `a > k_hand_follow_jump_rad_per_ms * h`, `Q = Q * R^(-(1 - k_hand_follow_jump_rad_per_ms * h / a))` (`R^x` the turn about `R`'s axis by `x a`). So only the part of a sub-step beyond the jump threshold is taken out of the drawn hand's movement.
3. Decay: `|o|` shrinks by `k_hand_follow_floor_mm_per_ms * dt`, `Q`'s angle by `k_hand_follow_floor_rad_per_ms * dt` (to zero at most).
4. The entry stores `A(now)`.

**When it does not sub-step.** With both offsets zero, the stamp unchanged and `now - switched_at > k_hand_follow_window_ns` (or no stamp), the resolve evaluates `A(now)` once, stores it and returns nullopt: the cost of an idle agent is one `humanArmPoses`.

**Application.** `humanArmPoses`, directly before `detail::solvedHoldArms`: when `motion.hand_follow` is set, each hand target's `palm` moves by its offset (chest components to world) and its `forward` and `up` turn by its rotation offset (chest frame to world); grip, hold, hints and open share stay the authored ones. The lance, buckler and melee branches do not read it.

Probes (all on `src/unbound/animation/interrupted_switch_test.cc`'s rig, BASE `fc8cdee`):
- `generated/probe/hands-hop-1/`: medium, 6 plain and 60 two-switch sequences at 1 ms. Plain: at most 39.9 mm per ms. Interrupted: 48 rows above 60 mm, up to 460.4 mm (left) and 450.9 mm (right), at the second stamp or at a later rule boundary.
- `generated/probe/hands-follow-2/`: the offset rule for the wrist at 60 Hz, two frame phases. All 36 plain rows: offset 0.0 on both hands. Floor 4 mm/ms: catch-up up to 217 ms. Floor 8: every row back on target within 50 ms, largest offset 324.7 mm; floor 12: 33 ms. Rule fixed before the run: the smallest floor with every catch-up at most 100 ms. Hand turn per ms: plain at most 11.9 degrees, interrupted up to 160.0. Both sanity rows inside their ranges.
- `generated/probe/hands-hop-2/`: plain switches on all three suits with the layout loadout (side arm, chaingun S on the small and, where there is one, the medium slot): wrist at most 35.5 mm per ms (light), turn at most 13.0 degrees per ms (heavy). Its medium rows differ from `hands-hop-1`'s where the loadout does (39.9 mm there with a chaingun M).
- `generated/probe/hands-follow-1/`: an earlier rule (a per-frame step bound that credits the target's movement) is not used: it hid jumps behind later movement and would lag when the view turns. Its cost row stands: one `humanArmPoses` takes 9 to 10 microseconds.

Numbers (in `hand_follow.hpp`):

| Constant | Value | Source |
|---|---|---|
| `k_hand_follow_jump_mm_per_ms` | 60.0 | 1.5 times the fastest plain wrist (39.9 mm/ms) |
| `k_hand_follow_jump_rad_per_ms` | 20 degrees in radians | 1.5 times the fastest plain turn (13.0 degrees/ms), rounded up |
| `k_hand_follow_floor_mm_per_ms` | 8.0 | probe `hands-follow-2` |
| `k_hand_follow_floor_rad_per_ms` | 4 degrees in radians | engineering: a half turn runs out in 45 ms, as the largest palm offset does |
| `k_hand_follow_substep_ns` | 1'000'000 | the resolution the jumps were measured at |
| `k_hand_follow_window_ns` | 600'000'000 | four switch times: every path of a three-switch sequence has ended |
| `k_hand_follow_snap_ns` | 1'000'000'000 | as `k_arm_follow_snap_ns` |

Cost: an agent inside the window takes up to about 18 evaluations per 60 Hz frame (0.18 ms); every other drawn agent one (0.01 ms).

### Public API sketch

`src/unbound/animation/body_motion.hpp`:

```cpp
/// \brief One drawn hand's offset from its authored target, in the chest bone's frame: `palm`
///   the palm centre's displacement (mm, components along the chest's `right`, `forward`, `up`),
///   `turn` the rotation vector (axis times angle, radians, chest components) the hand's axes
///   are turned by. Zero: the hand is on its target.
struct HandOffset {
    Vec3<double> palm{};
    Vec3<double> turn{};
    constexpr bool operator==(HandOffset const&) const = default;
};

/// \brief Both hands' offsets.
struct HandOffsets {
    HandOffset left{};
    HandOffset right{};
    constexpr bool operator==(HandOffsets const&) const = default;
};
```

and in `BodyMotion`, after `utility_arm`:

```cpp
    /// The hands' offsets from their authored targets while a hand is catching up after a jump
    /// of its target; unset draws the authored hands. Read only by `humanArmPoses`'s hold
    /// targets; `torsoSkeletonPose` ignores it. Set by the renderer from `heldHandFollow`, never
    /// by `bodyMotionTarget`, `approachBodyMotion` or `resolveBodyMotion` (their results leave it
    /// unset).
    std::optional<HandOffsets> hand_follow{};
```

`src/unbound/animation/human_arm_pose.hpp`, `humanArmPoses` `\detail`, one paragraph added after the reload rule: "With `motion.hand_follow` set, each hand's target is moved last: its palm by `C.right o.x + C.forward o.y + C.up o.z` (`o` the hand's `palm` offset, `C` the chest bone of `torsoSkeletonPose(state, aim.frame, motion)`), its `forward` and `up` turned by the rotation of `turn` taken in `C`'s axes; grip, hold, hints and open share are unchanged, and the arm is solved to the moved target. A zero offset changes nothing (bit for bit the result without it). The speed lance, the raised buckler and the melee arm ignore it."

`src/unbound/animation/hand_follow.hpp`:

```cpp
/// \brief The authored palm movement per millisecond above which a sub-step counts as a jump
///   (mm): 1.5 times the fastest plain switch. Engineering.
inline constexpr double k_hand_follow_jump_mm_per_ms = 60.0;
/// \brief The authored hand turn per millisecond above which a sub-step counts as a jump
///   (radians; 20 degrees). Engineering.
inline constexpr double k_hand_follow_jump_rad_per_ms = 20.0 * std::numbers::pi / 180.0;
/// \brief How fast a palm offset runs out (mm per ms). Engineering.
inline constexpr double k_hand_follow_floor_mm_per_ms = 8.0;
/// \brief How fast a turn offset runs out (radians per ms; 4 degrees). Engineering.
inline constexpr double k_hand_follow_floor_rad_per_ms = 4.0 * std::numbers::pi / 180.0;
/// \brief The longest sub-step the authored hands are compared over, ns (1 ms).
inline constexpr std::int64_t k_hand_follow_substep_ns = 1'000'000;
/// \brief How long after a switch stamp the authored hands are sub-stepped, ns (600 ms).
inline constexpr std::int64_t k_hand_follow_window_ns = 600'000'000;
/// \brief The longest pose-time gap the hands are continued over, ns (1 s).
inline constexpr std::int64_t k_hand_follow_snap_ns = 1'000'000'000;

/// \brief One authored hand in the chest frame: palm centre (mm) and axes (right, forward, up).
struct ChestHand {
    Vec3<double> palm{};
    std::array<Vec3<double>, 3> axes{};
};

/// \brief Both hands of `humanArmPoses(state, aim, now, m0, presentation)` in the chest frame of
///   `torsoSkeletonPose(state, aim.frame, m0)`, `m0 = motion` with `hand_follow` cleared: palm
///   `palmCenter(suit, arm) - C.origin` as components along `C.right`, `C.forward`, `C.up` (mm);
///   axes `cross(hand_forward, hand_up)`, `hand_forward`, `hand_up` as components in `C`.
/// \pre as `humanArmPoses`.
[[nodiscard]] std::array<ChestHand, 2> authoredChestHands(PlayerState const& state,
                                                          WeaponAim const& aim, TickPoint now,
                                                          BodyMotion const& motion,
                                                          AgentPresentation const& presentation);

/// \brief One agent's hand memory.
struct HandFollowHoldEntry {
    HandOffsets offsets{};
    std::array<ChestHand, 2> authored{};
    std::optional<TickPoint> switched_at{};
    std::int64_t last_ns = 0;
    bool valid = false;
    bool seen = false;
};

/// \brief The presentation-only hand memory of every drawn agent, keyed by `agent_id`. Lives in
///   a renderer, never in the simulation.
using HandFollowHold = std::unordered_map<std::uint64_t, HandFollowHoldEntry>;

/// \brief Advances `state.spawn.agent_id`'s entry of `hold` to `pose_ns` and returns the drawn
///   hands' offsets: nullopt while both hands are on their authored targets or not followed.
/// \pre as `humanArmPoses`; `now` is the tick of `pose_ns`.
/// \detail `motion.hand_follow` is ignored (treated as unset). With `A(t) =
///   authoredChestHands(state, aim, t, motion, presentation)` and `H = A(now)`'s source
///   `humanArmPoses`:
///   - Not followed: the speed lance is out, the buckler is up, or the left arm's hold is
///     `k_melee`. The entry becomes invalid; nullopt.
///   - Snap: no entry, an invalid entry, `pose_ns < last_ns` or `pose_ns - last_ns >
///     k_hand_follow_snap_ns`: both offsets zero, `authored = A(now)`, `switched_at` the
///     state's; nullopt.
///   - Idle: both offsets zero, `state.live.slots.switched_at` equal to the entry's, and no
///     stamp or `now - *switched_at > k_hand_follow_window_ns`: `authored = A(now)`; nullopt.
///   - Otherwise, per hand, with `dt = (pose_ns - last_ns) * 1e-6` ms and `t_0 = now - dt`:
///     1. when `state.live.slots.switched_at` is set and differs from the entry's (a new
///        stamp `s`): with `S = A(s)` and `P` the entry's `authored` hand, `palm += P.palm -
///        S.palm` and the turn becomes that of `Q * P.axes * inverse(S.axes)` (`Q` the rotation
///        of the entry's `turn`); `t_0 = s`, the hand compared from is `S`. Else the hand
///        compared from is `A(t_0)`. So across a stamp the drawn hand is where the last resolve
///        drew it;
///     2. over consecutive sub-steps from `t_0` to `now`, each `k_hand_follow_substep_ns` long
///        but the last (shorter), of `h` ms, from hand `a` to hand `b`: with `d = b.palm -
///        a.palm`, when `|d| > k_hand_follow_jump_mm_per_ms h`, `palm -= d (1 -
///        k_hand_follow_jump_mm_per_ms h / |d|)`; with `R = b.axes * inverse(a.axes)` of angle
///        `w`, when `w > k_hand_follow_jump_rad_per_ms h`, `Q = Q * R^(-(1 -
///        k_hand_follow_jump_rad_per_ms h / w))`;
///     3. `|palm|` shrinks by `k_hand_follow_floor_mm_per_ms dt` and `Q`'s angle by
///        `k_hand_follow_floor_rad_per_ms dt`, each to zero at most, keeping direction and axis.
///     `authored = A(now)`, `switched_at` the state's. The result is the offsets, nullopt when
///     both hands' are zero.
///   In every case `last_ns = pose_ns`, `seen = true`; `valid` is false only when not followed.
///   Consequences: while the authored hands move less than the jump thresholds per millisecond
///   and no stamp arrives, zero offsets stay zero (the result is nullopt at any frame rate,
///   whatever the view or the body does); between two resolves a drawn palm (authored palm plus
///   offset) moves by at most the sum over the sub-steps of `min(|d|, k_hand_follow_jump_mm_per_ms
///   h)` plus `k_hand_follow_floor_mm_per_ms dt`; with the authored hand free of jumps from some
///   time on, the offset is zero after at most `|palm| / k_hand_follow_floor_mm_per_ms` ms (and
///   the turn likewise); a second call with the same `pose_ns` and arguments changes nothing and
///   returns the same value. Entries of different agents are independent.
[[nodiscard]] std::optional<HandOffsets> resolveHandFollow(HandFollowHold& hold,
                                                           PlayerState const& state,
                                                           WeaponAim const& aim, TickPoint now,
                                                           BodyMotion const& motion,
                                                           AgentPresentation const& presentation,
                                                           std::int64_t pose_ns);

/// \brief `agent_id`'s offsets in `hold`: its entry's when it is valid and not both zero, else
///   nullopt. Changes nothing.
[[nodiscard]] std::optional<HandOffsets> heldHandFollow(HandFollowHold const& hold,
                                                        std::uint64_t agent_id);

/// \brief Drops every entry of `hold` not resolved since the previous call and clears the mark
///   on the rest. Call once per frame after the last suit is drawn.
void pruneHandFollowHold(HandFollowHold& hold);
```

`src/unbound/render/renderer3d_impl.cpp`: a member `m_hand_follow_hold`; `resolveHandFollows(s)` beside `resolveArmFollows(s)` (same agents, aims and motions, after it); `motionOf` and the ego's motion set `hand_follow` from `heldHandFollow`; the prune beside the arm follower's.

### Blast radius

- `body_motion.hpp` (`//src/unbound/animation:body_motion`): 198 dependents; two small structs and one optional field: sequencing step 1, alone.
- `human_arm_pose.hpp/.cpp` (`:human_arm`): one paragraph and one block before the solve. `hand_follow` is new (one dependent, the renderer). `renderer3d_impl.cpp`: the renderer's own file.
- Size: 8 files (`body_motion.hpp`, `hand_follow.hpp/.cpp`, `BUILD.bazel`, `human_arm_pose.hpp/.cpp`, `renderer3d_impl.cpp`, `docs/MAP.md`); two modules; about 110 coder turns.

### Derived data

- None of kernel hash, snapshot version, hold tables, tube tables, layouts: the follower is renderer memory, and with `hand_follow` unset every function returns what it returns today.
- Tests that construct `BodyMotion` field by field (designated initialisers stay valid; a test comparing whole motions gains the new default).
- `docs/STATUS.md`'s arm paragraph and `docs/MAP.md`'s animation list (orchestrator; the coder adds the MAP line for the new leaf).

## Acceptance criteria

- With `motion.hand_follow` unset or zero, `humanArmPoses` returns exactly what the parent commit returns.
- For each suit and each plain switch between its weapon slots (the layout loadout: side arm, small gun, medium gun where the suit has one), resolved at 60 Hz from 100 ms before the switch to 400 ms after: `resolveHandFollow` returns nullopt on every frame.
- For the medium and each two-switch sequence of the probe (start and both targets among side arm, small gun, medium gun; second switch 20, 50, 80, 110, 140 ms after the first), resolved at 60 Hz: between consecutive frames each drawn wrist moves by no more than the documented bound; the offsets are zero again within 100 ms of the last jump; at the end both hands are on their authored targets.
- The drawn hands of an agent whose view turns or whose body moves while its offsets are zero stay on the authored hands (nullopt).
- Lance out, buckler up and melee swing: not followed (entry invalid, nullopt), and following resumes from a snap.
- The renderer resolves the hand follower once per drawn agent per frame, passes `heldHandFollow` into the drawn motion and prunes the hold each frame (`renderer3d_impl.cpp`).
- `:hand_follow` is a dependency of the renderer only; `scripts/dependency-graph.sh --check` passes.

## Test contract

`authoredChestHands`: equals `humanArmPoses`' palms and axes moved into the chest frame (round trip to world within 1e-6 mm); independent of `motion.hand_follow`; a body yawed or leaned with the hands rigid on a settled hold gives the same chest hands.

`humanArmPoses` with `hand_follow`: zero offset is the identity; a pure palm offset moves the solved palm by that vector in the chest frame while the target stays in reach; a pure turn offset turns the hand axes by that rotation; the other hand is untouched; lance, buckler and melee results ignore it.

`resolveHandFollow`:
- Snap classes: first call, invalid entry, time going back, a gap above `k_hand_follow_snap_ns`.
- Idle: settled hold with and without an old stamp: nullopt, and the entry's `authored` is updated.
- Plain switch (each suit): nullopt throughout, at 60 Hz and at 240 Hz.
- Stamp continuity: at the first resolve after a second stamp the drawn palm (authored plus offset, in the chest frame) is within the documented bound of the palm drawn at the previous resolve, though the authored palm moved further.
- Jump inside a path (the sequence small -> medium -> small, second stamp 50 ms after the first, where the right hand's target leaves the returning gun about 1 ms later): the offset takes the part beyond the threshold; the bound holds per frame.
- Decay: with the authored hands at rest and a set offset, the palm offset shrinks by `k_hand_follow_floor_mm_per_ms dt` per resolve and reaches zero, the turn likewise; direction and axis kept.
- Idempotence at one `pose_ns`; independence of agents.
- Not followed: lance, buckler, melee; the entry invalid; the next followed resolve snaps.
- Boundaries: a sub-step exactly at the threshold absorbs nothing; `now - switched_at` exactly `k_hand_follow_window_ns` still sub-steps, one ns more is idle when the offsets are zero.

`heldHandFollow`, `pruneHandFollowHold`: as `heldArmFollow` and `pruneArmFollowHold` (valid and non-zero only; unseen entries dropped, marks cleared).

Smoke: a world with one medium agent switching small gun -> medium gun and 50 ms later to the side arm, stepped and folded as the client does, the follower resolved at 60 Hz and its result passed as `motion.hand_follow`: between consecutive frames the drawn right palm moves by no more than the documented bound (the capped sub-steps plus the floor), on at least one frame the authored right palm moved further than that, and 200 ms after the second switch both hands equal the authored ones.

Not to be tested: the constants' values, the measured offsets and catch-up times, the count of `humanArmPoses` calls.

## Playtest steps

- P-ARM-59 Hands through fast switching (each suit, third person from the front quarter and first person; switch between two tube guns and the side arm in quick succession, also back and forth before a switch has finished, also while turning the view fast): the hands sweep from the gun they held to the one they take. Correct: a quick, visible reach, done within a few frames; in a plain switch the hands are on the guns exactly as before; turning the view never pulls a hand off its gun. Wrong: a hand popping from one place to another; a hand lagging behind the gun it holds during a plain switch or a fast turn; a hand stuck off its gun after the switches have ended. Over: reaches so slow that a gun travels a long way unheld.

## Sequencing

1. `body_motion.hpp`: `HandOffset`, `HandOffsets`, `BodyMotion::hand_follow`. Builds alone (nothing reads it).
2. `human_arm_pose.hpp/.cpp`: the offsets applied before `detail::solvedHoldArms`.
3. `hand_follow.hpp/.cpp` and the `:hand_follow` target in `src/unbound/animation/BUILD.bazel`; the leaf's line in `docs/MAP.md`.
4. `renderer3d_impl.cpp`: the hold, `resolveHandFollows`, `heldHandFollow` into the drawn motions, the prune; the `:hand_follow` dep of its target. The picture changes here.

Not in parallel with `PLAN-second-stow-gun` on `human_arm_pose.hpp` (that plan adds one sentence there) or with another plan on `body_motion.hpp` or `renderer3d_impl.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`hand_follow` sits above `human_arm`, as `arm_follow` sits above `arm_pose`).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (renderer memory only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: plain switches of guns other than the chaingun S and M (a gun whose plain switch moves a wrist faster than 60 mm or turns a hand more than 20 degrees per ms would leave an offset in a plain switch: the second acceptance criterion finds it; the thresholds then rise to 1.5 times that gun's figure); the turn offset's behaviour (only the palm rule was run; the turn rule is its copy with rotations); interrupted sequences on the light and heavy; the large carrier's and the hand carry's sequences; a catching-up hand passing through a gun or the body; the look.
