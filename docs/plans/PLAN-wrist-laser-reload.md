# PLAN-wrist-laser-reload: the wrist laser is off while the left hand is busy

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "when reloading shotgun with activated wrist laser, the laser goes front still"; widened by the developer's decision recorded in docs/issues/low-26-11-03-10-laser-off-while-left-hand-busy.md ("the laser is off whenever the left hand cannot point because it is busy: while the speed lance is out, during a reload whose animation uses the left hand, and during weapon switch animations. It comes back on its own once the hand is free again.")
Concept sources: guidance/unbound - armors - public summary.csv row ",targeting laser,"wrist mounted on left arm, thus also available at any time, even when holding any weapon (they are stabilized by the utility arms anyhow)""; guidance/unbound - gunplay.csv row ",targeting-laser,"also always available, lot of uses, see below"". The developer's reading (planning session): the busy stretches are short and transient, and "available at any time, even when holding any weapon" means "with any weapon in hand", so the rule needs no `guidance/deviation-*.md`. No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The wrist laser sits on the back of the left hand. Whenever that hand is busy, the beam follows the hand and not the aim: in the shotgun's break it points forward from the breech, on the speed lance it runs along the view from the lance hand, and in a swing it sweeps with the fist. The developer's rule: the laser is off while the left hand is busy and comes back on its own when the hand is free. The rule lives in the sim, so the drawn beam, the left arm's pointing pose, the laser mark (spotting) and the large carrier's ballistic aim all stop together, and every viewer sees the same thing.

## Scope

- In:
  - A new pure predicate `leftHandBusy(state, now)` in a new leaf header `unbound/kinematics/left_hand.hpp`. It is true while any of these holds: the speed lance is out, a melee swing is out (any melee weapon), the current slot's draw is still running (every kind of switch), or the left hand works a side-arm reload (the pistol's magazine change, the shotgun's break after every shot).
  - `laserWanted` is false while `leftHandBusy`. The warm-up therefore drops to 0, and the laser returns on its own after a full warm-up once the hand is free (decided: the warm-up restarts). This holds for every carrier, including the large carrier's always-on laser.
  - `speedLanceOut` moves from `animation/weapon_progress.hpp` to the new header (kinematics needs it; animation keeps it through an include). `reloadMotion` gates on the new `leftHandReloading`, so the drawn reload and the laser rule cannot drift apart.
  - One scene script showing all five busy cases.
  - Closes ISSUE 26-11-03-10.
- Out (non-goals; do not add):
  - The pop when the laser arm comes back after the warm-up. It is the same snap as pressing the laser key and is tracked as ISSUE 26-09-30-11 (a).
  - Busy states other than the five above: grenade throw spin-up, the grapple, the flag carry. Neither the developer's rule nor the draft names them.
  - The put-away of the previous slot outlasting a short side-arm draw (presentation only, `slotStowProgress`). The rule follows the switch gate, not the stow animation.
  - Arm-slot weapons "always aimed by the targeting laser" (CSV) and ISSUE 26-09-29-10 (a melee swing during a switch). Leave both untouched.
  - No change to `laserShown`'s signature or body, to `physics_world.hpp`/`.cpp`, to serialization, or to any renderer.

## Current state

- `unbound/kinematics/wrist_laser.hpp` (target `//unbound/kinematics:wrist_laser`):
  - `laserWanted(state, now)`: on the large carrier it is `!large_laser_off` AND the draw has finished (it computes `now - *switched_at >= slotSwitchDuration(...)` itself); on every other slot it is `look.laser_on`.
  - `nextLaserWarmup` grows the warm-up by `dt`, capped at `k_laser_warmup_ns` (100 ms), while wanted, and returns 0 otherwise.
  - `laserShown(state)` needs the warm-up at the cap plus the flags. It carries `/// \todo ISSUE 26-11-03-10 ...` (the only code link of that issue).
- `src/unbound/physics/physics_world.cpp` ~l.1965-1980: `step()` writes `out.live.slots.*` (current, `switched_at`, `cooldown_remaining`, `magazine_reload_remaining`) and `out.live.melee.*` (`swing_remaining_ns`, `deployed`) **before** `out.live.look.laser_warmup_ns = nextLaserWarmup(out, now, tick_dt)`. So `laserWanted` already sees this tick's final slots and melee, and a busy hand zeroes the warm-up on the very tick it becomes busy, which makes `laserShown` false on that tick.
- Users of `laserShown` (all unchanged; they follow the warm-up):
  - the sim laser ray and mark: `physics/world_step.cpp:481`
  - the drawn beams: `app/world_overlays.cpp`, `app/preview_overlays.cpp`
  - the left arm's `k_laser` hold: `animation/human_arm_pose.hpp:1237`
- `ballisticAimApplies` (`physics/ballistic_aim.cpp:169`) reads `laser_warmup_ns` directly, so it follows too.
- `look.laser_warmup_ns` is serialized (`sync/serialization.cpp:780`), so joiners get it from the host.
- `src/unbound/animation/weapon_progress.hpp` (target `//src/unbound/animation:weapon_progress`):
  - It defines `speedLanceOut(state)` (`melee.deployed && holdsToDeploy(weapons[k_melee])`).
  - It defines `reloadMotion(state, now)`: nullopt while `speedLanceOut`, while `slotSwitchProgress < 1`, and unless the current slot holds a pistol with `magazine_reload_remaining > 0` or a shotgun with `cooldown_remaining > 0`.
  - The left arm takes `k_reload` for both reload kinds (`human_arm_pose.hpp` "Reload" rule).
  - MAP.md lists `speedLanceOut` under `weapon_progress.hpp`.
- `slotSwitchDuration` (`unbound/game/loadout.hpp:236`) is always > 0. Side-arm carrier: the suit's 150 ms / 10, rounded up to 20 ms. Arm slot and large carrier: 400 ms. Others: the suit's 150 ms.
- Capacity rule (`loadout.hpp`, "a side arm rides the side-arm carrier and no other"): the pistol and shotgun are only ever in the side-arm slot.
- Shotgun cooldown 900 ms (`common/weapon/weapons.hpp`). Melee swing 250 ms (`k_melee_grab_end` doc). Neither number goes into code or tests here.
- Existing tests that pin today's rule: `physics/weapon_warmup_test.cc` (`LaserWantedTest`, `NextLaserWarmupTest`, `LaserShownTest`), `animation/reload_motion_test.cc`. Both stay valid under the new contract (their states are not busy, or the busy part already matched).
- Issue closed by this plan: `docs/issues/low-26-11-03-10-laser-off-while-left-hand-busy.md`. Its open item "whether the warm-up restarts ... and whether the rule lives in the sim" is decided here: it restarts, and it lives in the sim.

## Design

- **New leaf header** `unbound/kinematics/left_hand.hpp`, new target `//unbound/kinematics:left_hand` (kinematics is one target per header):
  - Deps `//unbound/common:units`, `//unbound/common:weapon`, `//unbound/game:loadout`, `//unbound/game:speed_lance`, `//unbound/state:agent`.
  - Every one of these edges already exists in `scripts/dependency_rules.txt` (`kinematics -> game`, `kinematics -> state`) and in `check_structural_deps.sh` assertion 10's allowed set.
  - Include what you use; `weapon_progress.hpp`'s current includes show where `magazineReload`, `weapon::describe`, `holdsToDeploy` and `slotSwitchDuration` live.
- **`wrist_laser.hpp`**:
  - Includes `left_hand.hpp`; the `:wrist_laser` target gets the dep `:left_hand`.
  - `laserWanted` becomes: `if (leftHandBusy(state, now)) return false; if (largeCarrierCurrent(state)) return !large_laser_off; return laser_on;`. The large carrier's own switch check is removed, because `slotSwitchInProgress` covers it.
  - Drop deps that are now unused (`python3 scripts/unused_deps.py --check` decides; `//unbound/game:loadout` stays for `carrierClass`).
  - Delete the `\todo ISSUE 26-11-03-10` line from `laserShown`.
- **`weapon_progress.hpp`**:
  - Delete its `speedLanceOut` definition and include `unbound/kinematics/left_hand.hpp`, so every animation caller keeps compiling unchanged (same name, same namespace). Its target gets the dep `//unbound/kinematics:left_hand` (`animation -> kinematics` is allowed).
  - `reloadMotion` begins with `if (!leftHandReloading(state, now)) return std::nullopt;` and then computes the kind and progress as today.
  - `//unbound/game:speed_lance` stays a dep (`meleeSwingProgress` uses `holdsToDeploy`).
- **Melee swing test**: `state.live.melee.swing_remaining_ns > 0`, the sim's own swing field (replicated). The 50 ms put-back that follows the swing (presentation) ends inside the restarted 100 ms warm-up, so it needs no rule of its own.
- **Equality with the animation's switch progress**: `slotSwitchInProgress` is the integer comparison `now - *switched_at < d`. `slotSwitchProgress(state, now) < 1` is the same set for every `now >= *switched_at`: d > 0 and the ns counts are far below 2^53, so the double ratio is < 1 exactly when `elapsed < d`.
- **Threads**: none touched. The rule runs inside `step()` (sim thread, client prediction) and inside the pure pose functions as today.
- **Wire, config, keys**: no change. `KEYS.md` unchanged. With `marker_laser_toggle = true` the client's latch keeps `laser_held` up through a busy stretch, so the laser returns on its own there too.
- **Numbers**: no new constant. The busy windows come from the existing tables:
  - `slotSwitchDuration` (`game/loadout.hpp`)
  - `magazineReload(k_pistol)` and `weapon::describe(k_shotgun).cooldown` (`common/weapon`)
  - `meleeOf(w).swing` via `swing_remaining_ns`
  - the warm-up `k_laser_warmup_ns`, unchanged
- **Accepted consequences, stated by the developer's choices**:
  - With the laser held, every shotgun shot turns the laser off for its whole cooldown and one warm-up after. Firing again at the first chance therefore keeps it off, so no laser mark is made in between.
  - A large-carrier shot inside the first warm-up after releasing the lance or after a draw gets no ballistic aim. That was already true after a draw.

### Public API sketch

`unbound/kinematics/left_hand.hpp` (new). File comment: `// Whether an agent's left hand is busy (the speed lance, a melee swing, a slot switch's draw, a side-arm reload), so it cannot point the wrist laser. Pure functions of the state and a tick.`

```cpp
/// \brief Whether `state`'s speed lance is held out: `state.live.melee.deployed` and the melee
///   slot's weapon `holdsToDeploy` (game/speed_lance.hpp). False for every swung melee weapon,
///   whatever `deployed` says. Pure.
[[nodiscard]] inline bool speedLanceOut(PlayerState const& state);

/// \brief Whether the current slot's draw is still running at `now`: `state.live.slots.switched_at`
///   is set and `now - *switched_at < slotSwitchDuration(state.spawn.suit_type,
///   state.spawn.loadout.weapons, current)` with `current = state.live.slots.current`.
/// \detail False when `switched_at` is empty. True from the switch tick (`now == *switched_at`)
///   up to the last tick before `*switched_at + d`; false from `*switched_at + d` on, the tick the
///   switch part of the fire gate lifts (physics `step`) and `slotSwitchProgress`
///   (animation/weapon_progress.hpp) reaches 1. Every switch counts: hand-held, tube, side-arm,
///   arm-slot and large-carrier draws, and a switch to the melee slot or an empty slot. A `now`
///   before `*switched_at` counts as in progress. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool slotSwitchInProgress(PlayerState const& state, TickPoint now);

/// \brief Whether the left hand works a side-arm reload at `now`. True iff
///   `!speedLanceOut(state)`, `!slotSwitchInProgress(state, now)`, and, with `s =
///   state.live.slots.current` and `w = state.spawn.loadout.weapons[s]`, either `w == k_pistol`
///   with `magazineReload(k_pistol) > 0` and `state.live.slots.magazine_reload_remaining[s] > 0`
///   (the magazine change), or `w == k_shotgun` with `weapon::describe(k_shotgun).cooldown > 0`
///   and `state.live.slots.cooldown_remaining[s] > 0` (the break after every shot).
/// \detail False for every other weapon in the current slot (an empty slot included), whatever
///   its timers, and never true because of a timer on a slot other than the current one (passive
///   reloads do not count). A pistol firing with a full magazine (only its fire cooldown running)
///   is not reloading. Keyed on the weapon type; for an admitted loadout the pistol and shotgun
///   ride only the side-arm carrier. Exactly the states for which `reloadMotion`
///   (animation/weapon_progress.hpp) has a value. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool leftHandReloading(PlayerState const& state, TickPoint now);

/// \brief Whether `state`'s left hand is busy at `now` and cannot point the wrist laser:
///   `speedLanceOut(state)` OR `state.live.melee.swing_remaining_ns > 0` (a melee swing out, any
///   melee weapon, also after the slot was switched away from melee) OR
///   `slotSwitchInProgress(state, now)` OR `leftHandReloading(state, now)`.
/// \detail Read by `laserWanted` (kinematics/wrist_laser.hpp), so a busy hand stops the laser's
///   warm-up, beam, pointing arm, laser mark and ballistic aim for every viewer. Independent of
///   the suit beyond the switch duration, and of the look flags. Pure.
/// \pre as `slotSwitchInProgress`.
[[nodiscard]] inline bool leftHandBusy(PlayerState const& state, TickPoint now);
```

`unbound/kinematics/wrist_laser.hpp` (changed docs; signatures unchanged):

```cpp
/// \brief Whether `state` wants its wrist laser on at `now` (the tick `state` is for).
/// \detail False while `leftHandBusy(state, now)` (kinematics/left_hand.hpp: the speed lance out,
///   a melee swing out, the current slot's draw running, a side-arm reload), whatever the look
///   flags and whatever the carrier. Otherwise: with the large carrier current
///   (`largeCarrierCurrent(state)`) it is `!state.live.look.large_laser_off` (`laser_on` is
///   ignored there); on every other current slot it is `state.live.look.laser_on` (the laser key
///   held this tick; `large_laser_off` is ignored there). Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool laserWanted(PlayerState const& state, TickPoint now);

/// \brief The warm-up `step()` stores for `stepped` (this tick's state with every other field
///   already final, its `look.laser_warmup_ns` still the previous tick's value):
///   `min(stepped.look.laser_warmup_ns + dt, k_laser_warmup_ns)` when `laserWanted(stepped,
///   now)`, else 0.
/// \detail So with the 10 ms tick the laser is on for the first time on the 10th consecutive
///   wanted tick (100 ms), and drops to 0 on the first tick it is not wanted. In particular it
///   drops to 0 on the first tick the left hand is busy, and after a busy stretch (a switch's
///   draw included, on every carrier) it counts again from the first free tick, that tick
///   included. Pure.
/// \pre as `laserWanted`; `dt > 0`; `stepped.look.laser_warmup_ns` in [0, k_laser_warmup_ns].
[[nodiscard]] inline NanosecondI64 nextLaserWarmup(PlayerState const& stepped, TickPoint now,
                                                   NanosecondI64 dt);

/// \brief (unchanged text) ... Below the warm-up it is false whatever the look flags say.
/// \detail It takes no time, so it does not read `leftHandBusy` itself. On every state `step()`
///   produced while the left hand was busy, the warm-up is 0 and `laserShown` is false. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline bool laserShown(PlayerState const& state);   // body unchanged, \todo removed
```

`src/unbound/animation/weapon_progress.hpp` (changed doc of `reloadMotion`; `speedLanceOut` removed from here):

```cpp
/// \brief The current slot's reload animation at `now`: `nullopt` iff `!leftHandReloading(state,
///   now)` (kinematics/left_hand.hpp: no switch in progress, the lance not out, and a pistol
///   magazine change or a shotgun break running in the current slot). Otherwise, with `s =
///   state.live.slots.current`: a pistol -> `{k_pistol_magazine, clamp(1 - remaining / R, 0, 1)}`
///   with `R = magazineReload(k_pistol)` and `remaining = slots.magazine_reload_remaining[s]`; a
///   shotgun -> `{k_shotgun_break, clamp(1 - remaining / C, 0, 1)}` with `C =
///   weapon::describe(k_shotgun).cooldown` and `remaining = slots.cooldown_remaining[s]` (clamped
///   because a switch may leave the cooldown above `C`, giving 0). Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `now >= *state.live.slots.switched_at`
///   when set.
[[nodiscard]] inline std::optional<ReloadMotion> reloadMotion(PlayerState const& state,
                                                              TickPoint now);
```

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l`, out of 1107 targets in total:

| Header | Target | Dependents |
|---|---|---|
| `unbound/kinematics/left_hand.hpp` (new) | `//unbound/kinematics:left_hand` | 0 before this plan; afterwards the union of the two rows below |
| `unbound/kinematics/wrist_laser.hpp` | `//unbound/kinematics:wrist_laser` | 261 |
| `src/unbound/animation/weapon_progress.hpp` | `//src/unbound/animation:weapon_progress` | 127 (mostly inside the 261) |

`//unbound/state:agent` (488) and `physics_world.hpp` are **not** edited.

No header the whole tree includes is touched, and both edits keep the API stable: the signatures are unchanged and `speedLanceOut` stays reachable through `weapon_progress.hpp`.

Size: 5 code/BUILD files plus 1 scene script, 1 issue file deleted, 2 modules (kinematics, animation) plus a tools script, roughly 30-50 coder turns.

### Derived data

- Kernel identity hash: expected **unchanged**.
  - In `kernel_identity_test.cc` no agent ever holds the laser key, and there is no speed lance.
  - The only laser ever wanted is the heavy's always-on large-carrier laser. When its slot is current, the only busy state the scenario can reach is a draw, which already waited.
  - Melee swings start only with the melee slot current and end inside the 400 ms large draw that follows.
  - If the test fails anyway, find the busy state the scenario reached. If it is this rule's legitimate effect, update `k_kernel_identity_hash` and say so in the hand-off (the orchestrator updates STATUS "Current versions").
- Snapshot format: unchanged (no field added; `laser_warmup_ns` already serialized). Replays: no format change.
- Hold tables and `heldCases`: unaffected (they set `laser_warmup_ns` directly with no reload or switch running).
- Existing tests that hold the laser through `stepWorld` across a switch, swing or reload (e.g. `net/net_session_test.cc`, `tools/scene_viewer/scene_runner_test.cc`, `server/laser_spotting_smoke_test.cc`) may see the laser later than before. Move the test's timing or expectation to the new rule; never weaken the rule to fit a test.
- Scene shots: `human_hands_b_laser_melee_reload.sh` turns the laser on with no reload or swing, so it is unaffected. `hands_d_mortar_laser.sh`: a large draw, already off.

## Acceptance criteria

1. `leftHandBusy`, `slotSwitchInProgress`, `leftHandReloading` and `speedLanceOut` exist in `unbound/kinematics/left_hand.hpp` with the Doxygen above. `speedLanceOut` is defined nowhere else.
2. `laserWanted(state, now)` is false whenever `leftHandBusy(state, now)`, for every suit, every carrier of the current slot (side-arm, small, medium, large, arm, melee, empty), and every combination of `laser_on`/`large_laser_off`.
3. When not busy, `laserWanted` returns exactly what it returned before this plan: `!large_laser_off` on the large carrier, `laser_on` otherwise.
4. Through `stepWorld`, for each suit (light, medium, heavy) with the laser key held and the laser warm, the agent's `laserShown` is false and its `look.laser_mark` empty (with a second agent on the aim ray) on every tick of each of these stretches:
   - the shotgun's cooldown after a shot
   - a pistol magazine reload
   - a slot switch's draw
   - a melee swing
   - and, for a heavy with its large-carrier slot current and the laser key *not* held, the speed lance held out
5. After each of those stretches ends (first tick with `leftHandBusy` false), `laserShown` is false for the following `k_laser_warmup_ns / k_physics_tick_ns - 1` ticks and true from the `k_laser_warmup_ns / k_physics_tick_ns`-th free tick on, counting the first free tick as the first, with no new press of the laser key.
6. `reloadMotion(state, now).has_value() == leftHandReloading(state, now)` for every state; the existing `reload_motion_test.cc` passes unchanged.
7. ISSUE 26-11-03-10's file is deleted, and `grep -rn '26-11-03-10' --exclude-dir=.claude --exclude-dir=docs .` finds nothing in code.
8. `tools/scene_viewer/scenes/human_hands_d_laser_busy.sh` exists and runs: one beam-on, one busy and one beam-back shot per case, side and first person at 1280x720.
9. Merge gates pass: `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check`.

## Test contract

Tests from the headers only. Use relations to the tables (`slotSwitchDuration`, `magazineReload`, `weapon::describe(...).cooldown`, `meleeOf(...).swing`, `k_laser_warmup_ns`, `k_physics_tick_ns`), never literal durations.

- **`speedLanceOut(state)`**:
  - Classes: `deployed` true/false × melee slot holding `k_speed_lance` / `k_melee` / `k_shock_lance`.
  - True only for deployed + speed lance.
- **`slotSwitchInProgress(state, now)`**:
  - Classes: `switched_at` empty → false. `switched_at = T` with the current slot carried by each carrier class (side-arm, small/medium hand-held, large on a heavy, the occupied arm slot, melee, empty slot):
    - true at `now = T` and at `T + d - 1 ns`
    - false at `T + d` and at `T + d + tick`
    - with `d = slotSwitchDuration(suit, weapons, current)`
  - For every suit.
  - Relation: for `now >= T`, `slotSwitchInProgress(state, now) == (slotSwitchProgress(state, now) < 1.0)`. This test lives where `weapon_progress` is reachable, i.e. an animation test.
  - Precondition violations (current out of range, invalid suit): undefined, not tested.
- **`leftHandReloading(state, now)`**:
  - True:
    - current pistol with `magazine_reload_remaining[s] > 0`
    - current shotgun with `cooldown_remaining[s] > 0`
  - False:
    - pistol with only `cooldown_remaining` running (full magazine)
    - shotgun with no cooldown
    - any other weapon (e.g. a disc launcher, a chaingun) with either timer running
    - an empty current slot with timers set
    - a reloading pistol or shotgun in a slot that is not current
    - each true case while a switch is in progress
    - each true case while `speedLanceOut`
  - Boundary: `remaining` equal to 1 ns → true, 0 → false.
- **`leftHandBusy(state, now)`**:
  - Each of the four terms alone makes it true; all four absent → false.
  - `swing_remaining_ns` 1 ns → true, 0 → false, also with the current slot not the melee slot.
  - Independent of `laser_on`/`large_laser_off`.
- **`laserWanted(state, now)`**: for each busy term × {large carrier current, side-arm current, small current} × all four flag combinations → false. Not busy → the old table (`LaserWantedTest`'s cases still pass).
- **`nextLaserWarmup`**: from the cap, a busy `stepped` → 0. Not busy and wanted → +dt capped.
- **`reloadMotion`**: `has_value()` equals `leftHandReloading` over the classes above. Kind and progress as today.
- **Smoke (through `stepWorld`, physics test)**: one medium agent with loadout `{k_melee, k_shotgun, k_chaingun_s, k_chaingun_m}` and a second agent standing on its aim ray 10 m ahead. Hold `laser_held` every tick.
  1. Select the shotgun and step until `laserShown`, so the mark names the second agent.
  2. Fire once. On every tick while the current slot's `cooldown_remaining > 0`: `laserShown` false and `laser_mark` empty.
  3. Then: false for the first `k_laser_warmup_ns / k_physics_tick_ns - 1` free ticks, true with the mark set again on the next.
  4. Then select `k_chaingun_m`: off from the switch tick through the draw, back after a warm-up.
  5. Then press melee: off while `swing_remaining_ns > 0`, back after a warm-up.
  - Second smoke: a heavy with `{k_speed_lance, k_shotgun, k_chaingun_s, k_disc_launcher_m, k_mortar}`, the mortar slot selected, laser key never held.
    1. Step until `laserShown`.
    2. Hold `melee_held` for a stretch: `laserShown` false on the first deployed tick and on every deployed tick.
    3. Release: back after a warm-up.
  - Use the `weapon_warmup_test.cc` or `laser_mark_test.cc` setup idioms.
- **Do not test**: the 100 ms, 900 ms, 250 ms, 20/150/400 ms values as literals; the laser arm's pose during the return (covered by existing hold tests); internal ordering inside `step()` beyond what `laserShown`/`laser_mark` show; renderer output (the beam follows `laserShown`, already tested).

## Playtest steps

P-WPN-53, "Laser off while the left hand is busy". Settings: `./play --host`, `testbed`, bots on, third person (C) unless stated; laser = middle mouse held.

- Medium, loadout melee sword, shotgun, chaingun S, chaingun M.
  - Shotgun drawn, hold middle mouse, fire. Correct:
    - the beam and the pointing arm vanish at the shot
    - the left hand works the breech with no beam
    - about a second later the beam is back by itself while you keep holding
  - Wrong: a beam leaving the hand at the breech, pointing forward or sweeping. The laser not coming back until you release and press again.
  - Over: the beam gone while the hand is free, for example while the chaingun S fires with the laser held, or flickering with no reload running.
  - First person, same: no beam line from the screen edge during the break.
- Same suit with a pistol instead of the shotgun: empty the magazine or press R with the laser held. The beam is off during the magazine change and back right after. Single pistol shots with a full magazine keep the beam.
- Laser held, switch chaingun S → chaingun M (keys 3/4). The beam blinks off for the switch and comes back.
- Laser held, chaingun S drawn, press E (sword swing). No beam through the swing; back after it.
- Heavy, loadout melee Speed Lance, shotgun, chaingun S, disc launcher M, mortar; mortar drawn (its laser is always on). Hold E:
  - no beam on the lance hand
  - in first person no second bright line to the crosshair beside the lance tip
  - release: the mortar laser is back just after
- Repeat the medium shotgun case with `marker_laser_toggle = true` in `configs/default.input.cfg` (laser toggled on, not held): the laser comes back after the break without touching middle mouse.
- Joiner (`./play --connect <host IP>`): the host does the shotgun case. On the joiner's screen the host's beam goes off at the shot and returns at the same moment as on the host.

Scene for the reviewer and art-critic: `bazel build //tools/scene_viewer && tools/scene_viewer/scenes/human_hands_d_laser_busy.sh` (run outside the sandbox).

## Sequencing

1. **Leaf header and animation switch-over** (presentation unchanged):
   - Add `unbound/kinematics/left_hand.hpp` with the four functions and their Doxygen, plus the `cc_library(name = "left_hand", hdrs = ["left_hand.hpp"], deps = [...])` in `unbound/kinematics/BUILD.bazel`.
   - In the same step, delete `speedLanceOut` from `src/unbound/animation/weapon_progress.hpp`, include `unbound/kinematics/left_hand.hpp` there, add `//unbound/kinematics:left_hand` to `:weapon_progress`'s deps, and make `reloadMotion` gate on `leftHandReloading` with the new Doxygen.
   - These cannot be split: a TU seeing both definitions of `speedLanceOut` fails to compile.
   - `bazel build //...` and `bazel test //src/unbound/animation/... //src/unbound/app/...` green (no behaviour change).
2. **Sim rule**:
   - In `unbound/kinematics/wrist_laser.hpp` include `left_hand.hpp`, rewrite `laserWanted`, update the Doxygen of `laserWanted`, `nextLaserWarmup` and `laserShown`, and remove the `\todo ISSUE 26-11-03-10` line.
   - Add `:left_hand` to `:wrist_laser`'s deps and drop deps the checker reports unused.
   - Delete `docs/issues/low-26-11-03-10-laser-off-while-left-hand-busy.md`.
   - `tools/run_tests.sh` green; adjust any existing test whose timing assumed the laser through a busy stretch (see Derived data); `kernel_identity_test` expected green unchanged.
3. **Scene**: add `tools/scene_viewer/scenes/human_hands_d_laser_busy.sh` in the style of `human_hands_b_laser_melee_reload.sh`:
   - Out dir default `/tmp/unbound_sv/human_hands_d_laser_busy`; cameras `side` and `first`; `--size 1280x720`; header comment listing correct and wrong per case.
   - Runs:
     - `shotgun`: `--suit medium --weapons melee,shotgun,chaingun_s,chaingun_m,none,none --laser --do "switch:1@0,fire@300" --at 290,750,1400` (beam; no beam with the fist at the breech; beam back).
     - `pistol`: `--suit medium --weapons melee,pistol,chaingun_s,chaingun_m,none,none --laser --do "switch:1@0,fire@300,reload@350" --at 290,850,1600`.
     - `switch`: `--suit medium --weapons melee,pistol,chaingun_s,chaingun_m,none,none --laser --do "switch:2@0,switch:3@400" --at 390,480,700`.
     - `melee`: `--suit medium --weapons melee,pistol,chaingun_s,chaingun_m,none,none --laser --do "switch:2@0,melee@300" --at 290,400,700`.
     - `lance`: `--suit heavy --weapons speed_lance,shotgun,chaingun_s,disc_launcher_m,mortar --do "switch:4@0,melee_hold:600@700" --at 600,900,1500` (no `--laser`: the large carrier's laser is always on).
   - All shot times are 10 ms multiples and lie at least 50 ms clear of every on/off edge (computed from 20 ms side-arm draw, 150 ms hand draw, 400 ms large draw, 100 ms warm-up, 900 ms shotgun cooldown, 1 s pistol magazine reload, 250 ms swing).

None of these steps can run in parallel with another plan that edits `wrist_laser.hpp`, `weapon_progress.hpp` or the kinematics/animation BUILD files. Otherwise the files are disjoint from the open `commands-*` and `default-drop-duel` plans.

For the orchestrator on landing:
- MAP.md: move `speedLanceOut` from the `weapon_progress.hpp` line to a new `left_hand.hpp` entry in the kinematics list (`leftHandBusy`, `slotSwitchInProgress`, `leftHandReloading`, `speedLanceOut`).
- STATUS.md: the "Wrist laser" bullet gains "off while the left hand is busy (`kinematics/left_hand.hpp`); the warm-up restarts".
- PLAYTEST: add P-WPN-53.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometric premise; scene timings computed from the table values above, not probed.)
- [x] Playtest and issue IDs are free or exist (P-WPN-53 free, last is P-WPN-52; ISSUE 26-11-03-10 exists); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`left_hand.hpp` includes only common, game, state).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time: the rule compares integer `NanosecondI64` and `TickPoint` differences only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
