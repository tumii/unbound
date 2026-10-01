# PLAN-weapon-warmup: chaingun spin-up and wrist-laser start time

Status: ready
High pair: yes (sim rule, fire gate, authored-action gate, wire and snapshot layout, kernel identity hash)
Backlog source: `docs/backlog/housekeeping.md`, "playtest findings 10-01": "add spinup for chaingun, too" and "add time for laser start (100ms)". Developer in the planning session 2026-10-01: "add spinup for chaingun, see csv, animated as starting to spin, bar in hud like spinup of grenade throw".
Concept sources: `csvs/unbound - numbers - weapons.csv` rows "small chaingun,s,large projectile,3000,fast,medium,-,none,spinup 0.25[s]", "medium chaingun,m,…,spinup 0.5[s]", "large chaingun,l,…,spinup 0.75[s]"; `csvs/unbound - weapons - public summary.csv` row "chaingun,heavy fast projectiles, high rof, small spinup time, no reload, best at continuous damage" and "(medium) 5-barrel chaingun, increased spinup", "(large) … increased spinup".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-10-01, this session):
- D1 The laser is the **wrist laser**, as a **sim rule**. V must be held 100 ms before the laser counts as on. Until then no viewer sees a beam, the left arm does not point, and the ballistic aim gets no mark. The large carrier's always-on laser likewise starts 100 ms after the large weapon's draw is finished. Release is instant.
- D2 Chaingun **spin-down runs at the spin-up rate** (linear decay). A slot switch resets the spin to 0.

## Goal

Chainguns have to spin up before the first round, as the weapon CSV demands (0.25/0.5/0.75 s for S/M/L). This makes them a commitment instead of an instant hose: you see the barrels start to turn and a HUD bar fill like the grenade throw's. The wrist laser gets a 100 ms start, so tapping V cannot flash a mark or a ballistic solve. Both rules live in the deterministic sim, so prediction, the server and every viewer agree (TARGET "Deterministic simulation", "Server-authoritative multiplayer").

## Scope

- In:
  1. The weapon catalogue gains a spin-up per weapon: the three chainguns per the CSV, 0 for every other weapon.
  2. The fire level moves from `PlayerIntents::fire_held` to `PlayerControls::fire_held`, so it is on the wire every tick. The server then knows the spin of an authoring client.
  3. Per-agent spin state (`AgentSlots::spin_ns`, `spin_rising`), advanced by `step()`. The fire gate refuses a spin-up weapon until it is spun up. This covers the deciding path and in-time authored `k_fire`.
  4. Per-agent laser warm-up (`AgentLook::laser_warmup_ns`). `laserShown` and the ballistic aim require it complete.
  5. Barrel animation driven by the spin. The HUD weapon row shows the spin fraction while spinning.
  6. Snapshot format 58, a new kernel identity hash, and docs in the headers.
- Out (non-goals, follow-ups):
  - A spin-up/spin-down sound. Sound design is its own backlog line ("do some sound design (complaints about chaingun hurting ears etc.)").
  - Energy or heat cost of spinning, and spin while not equipped.
  - Spin-up for any weapon other than the three chainguns.
  - A laser start animation (beam growing). The beam simply appears when warm.
  - Retuning chaingun damage to compensate.

## Current state

- Weapon catalogue: `unbound/common/weapon/weapons.hpp` (`k_weapons`, chaingun rows `k_chaingun_s/m/l`, `firing.automatic = true`, cooldowns 66.7/50/40 ms). Per-weapon extensions are sparse tables (`unbound/common/extension.hpp`, e.g. `weapon/magazine.hpp` + `ExtensionTable<weapon::Magazine>`). Accessors such as `magazineRounds(t)` live in `unbound/common/weapon/weapon_table.hpp`. All of these are in target `//unbound/common:weapon`.
- Inputs: `src/unbound/physics/agent_input.hpp`. `PlayerControls` (on the wire every tick, has `laser_held`) and `PlayerIntents` (local edges and levels: `fire_held`, `fire_pressed`, …). In authored mode the server applies `AgentAction`s (`physics/agent_action.hpp`) and never sees intents (`server/game_server.hpp:243-250`). So the server cannot know a remote client's fire level today.
- Producers of `intents.fire_held`: `input/keymap.cpp:98`, `sync/latched_input_buffer.hpp` (latch), `app/tutorial_boss.hpp:143`, `testing/net_test_util.hpp:76`, `tools/scene_viewer/scene_script.cpp:704,709`, 29 test files. Serialized in `sync/serialization.cpp:475/489` (intents encoding).
- Fire decision: `physics/physics_world.cpp` ~1912-1985. `FireGateInputs` and `fireGate` are in `physics/action_gate.hpp:53-64`. Automatic weapons fire on `input.intents.fire_held`. Late authored fires (`authored.takeLate(k_fire)`) check only round, ammo and that the weapon fires rounds. In-time authored fires check `fireGate`.
- State: `physics/state.hpp`. `AgentSlots` holds `current`, `previous`, `switched_at`, `cooldown_remaining`, magazines. `AgentLook` holds `laser_on` (a raw copy of `laser_held`) and `large_laser_off` (the dumb-fire latch, `nextLargeLaserOff` in `physics_world.hpp:24-36`).
- Laser shown: `laserShown` and `largeCarrierCurrent` in `src/unbound/animation/human_arm_pose.hpp:568-588`. Consumers:
  - human arms (`humanArmPoses`, left `k_laser`)
  - `app/preview_overlays.{hpp,cpp}`, which ORs the local key (`PreviewOverlayInputs::laser_on`, `PreviewFrame::laser_on`, `smallLaserPreviewOn`) with `laserShown(ego)`
  - other agents' beams
- Ballistic aim: `physics/ballistic_aim.hpp` `ballisticAimApplies` (`!large_laser_off`, free heading, large carrier, gravity round).
- Barrel spin: `animation/weapon_motion.hpp:278-297` `chaingunSpinAngle(state, slot, now)` turns while the slot's cooldown > 0. Callers: `render/entity_effects.cpp:477`, `render/renderer.cpp:1251`.
- HUD: `render/hud_bar_values.hpp` `weaponRowFill(snap, slot)` (cooldown or magazine reload). `armFillFraction` is the grenade spin-up bar this plan mirrors (charge / spin-up while charging, else the reload).
- Snapshot format: `sync/serialization.hpp:133`, `k_snapshot_format_version = 57`.
- Kernel identity: `physics/kernel_identity_test.cc` (`k_kernel_identity_hash = 0x8ec29a4db18edd3a`). Its scenario holds fire `(t + a) % 37 < 6` (6 ticks) and asserts a chaingun fired (line 437). With a spin-up of at least 25 ticks that assertion fails, so the scenario changes in this plan.
- STATUS.md: "Laser ballistic aim" (~line 763), "Wrist laser" (~line 463), "Trajectory tube (C) and marker laser (V)" (~line 290).

## Design

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| chaingun S/M/L spin-up | 250 / 500 / 750 ms | weapons CSV rows "spinup 0.25[s]" / "0.5[s]" / "0.75[s]" | `unbound/common/weapon/spinup.hpp` extension table |
| spin-down rate | = spin-up rate (1 ns of spin lost per ns released) | D2 | rule in `step()` |
| `k_laser_warmup_ns` | 100 ms | backlog "add time for laser start (100ms)", D1 | `src/unbound/physics/wrist_laser.hpp` |

Every spin-up and the warm-up are whole multiples of the 10 ms tick. So "spun up" and "warm" happen on exact ticks: 25/50/75 ticks for S/M/L, 10 ticks for the laser.

### Data and modules

- **New** `unbound/common/weapon/spinup.hpp` (in `//unbound/common:weapon`): `struct Spinup { NanosecondI64 time; }`, `k_spinup_extensions` for the three chainguns, and `ExtensionTable<weapon::Spinup>`. The accessor `weaponSpinup(t)` goes into `weapon_table.hpp` beside `magazineRounds`.
- **Moved field**: `PlayerIntents::fire_held` is removed and `PlayerControls::fire_held` added (after `laser_held`). Every producer and consumer listed under "Current state" switches over. `LatchedInputBuffer` latches `controls.fire_held`. `KeyMapper` derives `fire_pressed` from the same level as before. This is a rename of the level's home, not a behaviour change, and step 2 lands it alone.
- **New state**:
  - `AgentSlots::spin_ns` (`NanosecondI64`, 0 default)
  - `AgentSlots::spin_rising` (`bool`, false default)
  - `AgentLook::laser_warmup_ns` (`NanosecondI64`, 0 default)

  A freshly spawned state has all three at their defaults.
- **New header** `src/unbound/physics/wrist_laser.hpp`, header-only, added to `//src/unbound/physics:types` `hdrs`. It is new and its only deps are `state.hpp` and `game/loadout.hpp`, both already in `:types`. It holds `k_laser_warmup_ns`, `largeCarrierCurrent` and `laserShown` (both **moved** from `animation/human_arm_pose.hpp`, which now includes `wrist_laser.hpp`; callers keep compiling through that include), plus the new `laserWanted` and `nextLaserWarmup`. Dependency direction: animation → physics:types already exists; no new package edge.
- **Rules in `step()`** (`physics_world.cpp`). Both run after this tick's slot switch and `nextLargeLaserOff`:
  - Spin. `w = prev.loadout.weapons[new_current_slot]`, `S = weaponSpinup(w)`. If `S == 0`: `spin_ns = 0`, `spin_rising = false`. Otherwise:
    - `base = (new_current_slot != prev.slots.current) ? 0 : prev.slots.spin_ns`
    - `level = input.controls.fire_held && prev.vitals.spawn_hold_remaining_ns <= 0`
    - level true: `spin_ns = min(base + tick_dt, S)`, `spin_rising = true`
    - level false: `spin_ns = max(base - tick_dt, 0)`, `spin_rising = false`

    Melee lock, overcharge and an empty magazine do not stop the spin.
  - Fire gate. `FireGateInputs` gains `bool spun_up = true`, set to `S == 0 || new spin_ns >= S`, and `fireGate` requires it. This applies to the deciding path (automatic weapons read `input.controls.fire_held`, others the `fire_pressed` edge as today) and to in-time authored `k_fire`. Late authored `k_fire` does **not** check the spin, just as it does not check the cooldown: the author's own prediction gated it.
  - Laser warm-up. `out.look.laser_warmup_ns = nextLaserWarmup(out_state_without_warmup, now, tick_dt)`. Here `now` is the tick being produced, the same stamp `switched_at` gets on a switch.
- **Ballistic aim** (`ballistic_aim.cpp`): `ballisticAimApplies` additionally requires `author.look.laser_warmup_ns >= k_laser_warmup_ns`. The authored path replays the solve with the same state, so the server agrees.
- **Preview overlays**: the local-key shortcut goes. `PreviewOverlayInputs::laser_on`, `PreviewFrame::laser_on` and `smallLaserPreviewOn` are removed, and the ego's beam and lasered-agent tube follow `laserShown(ego)` of the predicted ego alone (`L = laserShown(ego)`). A beam that ignored the warm-up for one tick of input latency would defeat D1. The one-tick latency the old shortcut hid is now inside the 100 ms warm-up.
- **Presentation**:
  - `chaingunSpinAngle(state, slot, now)` is re-specified (API sketch), callers unchanged.
  - `render::weaponRowFill` shows `spin_ns / S` for the current slot while `spin_ns > 0`.
  - The 2D backend gets the barrel spin through the same function.
- **Wire**: `k_snapshot_format_version = 58`.
  - `PlayerControls` carries `fire_held` (a bool after `laser_held`), and the intents encoding drops it.
  - `AgentSlots` carries `spin_ns` (encoded like `cooldown_remaining`), then `spin_rising` (`u8`, 0 or 1, any other value rejected).
  - `AgentLook` carries `laser_warmup_ns` (encoded like `spin_ns`) after `large_laser_off`.

  Document all three in the version comment block. No back-compat readers (GUIDELINES "On-disk formats are unversioned in dev"). Old recordings and replays become unreadable, which is accepted.
- **Kernel identity**: change the scenario's fire pattern so every hold lasts at least 100 ticks (e.g. `(t + a) % 151 < 100`; any pattern works as long as the chaingun assertion at line 437 holds with the spin-up), then re-pin the hash. Name both changes in the commit message (the file's own rule: a plan that changes sim behaviour and the snapshot layout).
- Threads: none new. The sim thread steps, and render reads the published state.

### Public API sketch

```cpp
// unbound/common/weapon/spinup.hpp
namespace unbound::common::weapon {
/// \brief A weapon that must spin up before it fires: `time` of continuous fire level until the
///   first round may leave (weapons CSV, "spinup").
struct Spinup {
    NanosecondI64 time = 0 * ns;
};
/// \brief \ref Spinup of every spin-up weapon: the three chainguns.
inline constexpr std::array k_spinup_extensions = /* chaingun_s 250 ms, _m 500 ms, _l 750 ms */;
}  // + ExtensionTable<weapon::Spinup> specialization

// unbound/common/weapon/weapon_table.hpp
/// \brief Time `t` needs at full fire level before its first round: the `Spinup` extension's
///   `time`, 0 for a weapon without one (every weapon but the three chainguns).
/// \detail For the chainguns: strictly increasing from S to M to L, and each a whole multiple
///   of 10 ms. Pure, constexpr.
[[nodiscard]] constexpr NanosecondI64 weaponSpinup(weapon::WeaponType t);

// src/unbound/physics/agent_input.hpp -- PlayerControls gains (and PlayerIntents loses):
///   `fire_held`: the fire key's level this tick. Automatic weapons fire on it, and `step()`
///   spins a spin-up weapon while it is held (`AgentSlots::spin_ns`). On the wire every tick, so
///   the server spins an authoring client's weapon exactly as its prediction did.
bool fire_held = false;

// src/unbound/physics/state.hpp -- AgentSlots gains:
/// The current slot's spin: how long its spin-up weapon has effectively been held, in
///   [0, weaponSpinup(weapons[current])]; always 0 when that spin-up is 0. step(): a tick on
///   which `current` changed starts from 0; otherwise from `prev`'s value. While
///   `controls.fire_held` is set and the body is not spawn-held it grows by the tick (capped at
///   the spin-up), otherwise it shrinks by the tick (floored at 0). The weapon fires only on a
///   tick that ends with this equal to its spin-up (`FireGateInputs::spun_up`).
NanosecondI64 spin_ns = 0 * ns;
/// Whether this tick's step grew or held the spin (fire level set, spin-up weapon current):
///   true while spinning up or at full spin, false while spinning down or idle. Presentation reads
///   it to turn the barrels the right way; the sim never branches on it.
bool spin_rising = false;

// src/unbound/physics/state.hpp -- AgentLook gains:
/// How long the wrist laser has been wanted without a break (`laserWanted`), capped at
///   `k_laser_warmup_ns`; 0 while not wanted. Written by step() via `nextLaserWarmup`.
NanosecondI64 laser_warmup_ns = 0 * ns;

// src/unbound/physics/action_gate.hpp -- FireGateInputs gains:
bool spun_up = true;  ///< the slot's weapon has no spin-up, or its spin reached it this tick
/// \brief The fire gate (…as today…) and `spun_up`.
[[nodiscard]] bool fireGate(FireGateInputs const& inputs);

// src/unbound/physics/wrist_laser.hpp  (new, in //src/unbound/physics:types)
/// \brief How long the wrist laser must be wanted before it is on (developer playtest
///   2026-10-01, "add time for laser start (100ms)").
inline constexpr NanosecondI64 k_laser_warmup_ns = 100'000'000 * ns;

/// \brief Whether `state`'s current slot is occupied and carried by the large carrier:
///   `carrierClass(state.suit_type, state.loadout.weapons, current) == k_large`. Pure.
/// \pre `state.slots.current < k_inventory_slot_count`.
[[nodiscard]] bool largeCarrierCurrent(PlayerState const& state);

/// \brief Whether `state` wants its wrist laser on at `now` (the tick `state` is for).
/// \detail Large carrier current (`largeCarrierCurrent`): `!state.look.large_laser_off` AND the
///   draw is finished: `!state.slots.switched_at` or `now - *switched_at >=
///   slotSwitchDuration(suit_type, loadout.weapons, current)`. Every other current slot:
///   `state.look.laser_on` (the laser key held this tick); `large_laser_off` is ignored there.
///   Pure.
/// \pre `state.slots.current < k_inventory_slot_count`; `state.suit_type` valid.
[[nodiscard]] bool laserWanted(PlayerState const& state, TickPoint now);

/// \brief The warm-up `step()` stores for `stepped` (this tick's state with every other field
///   already final, its `look.laser_warmup_ns` still the previous tick's value):
///   `min(stepped.look.laser_warmup_ns + dt, k_laser_warmup_ns)` when
///   `laserWanted(stepped, now)`, else 0.
/// \detail So the laser is on for the first time on the 10th consecutive wanted tick (100 ms
///   at the 10 ms tick), drops to 0 on the first tick it is not wanted, and a switch to the large
///   carrier counts only from the tick its draw is finished. Pure.
/// \pre as `laserWanted`; `dt > 0`; `stepped.look.laser_warmup_ns` in [0, k_laser_warmup_ns].
[[nodiscard]] NanosecondI64 nextLaserWarmup(PlayerState const& stepped, TickPoint now,
                                            NanosecondI64 dt);

/// \brief Whether `state`'s wrist laser is on (beam drawn for every viewer, left arm pointing):
///   `state.look.laser_warmup_ns >= k_laser_warmup_ns` AND (large carrier current ?
///   `!state.look.large_laser_off` : `state.look.laser_on`). Pure.
/// \pre `state.slots.current < k_inventory_slot_count`.
[[nodiscard]] bool laserShown(PlayerState const& state);

// src/unbound/physics/ballistic_aim.hpp -- ballisticAimApplies gains one condition:
///   ... and the wrist laser is warm: `author.look.laser_warmup_ns >= k_laser_warmup_ns`.

// src/unbound/animation/weapon_motion.hpp -- re-specified:
/// \brief Barrel spin angle in radians for the weapon in `slot`, in [0, 2*pi).
/// \detail 0 unless the weapon is a chaingun (`chaingunBarrelCount(w) > 0`), `slot` is
///   `state.slots.current` and `state.slots.spin_ns > 0`. Then, with `S = weaponSpinup(w)`,
///   `s = spin_ns`, `period = chaingunBarrelCount(w) * cooldown(w)` (one barrel step per shot at
///   full spin) and `omega = 2*pi / period`:
///   - `s >= S` and `spin_rising`: `2*pi * ((now mod period) / period)` (full spin, as today);
///   - `spin_rising`, `s < S`: `omega * s^2 / (2 S)` reduced mod 2*pi (accelerating from rest);
///   - not `spin_rising`: `-omega * s^2 / (2 S)` reduced mod 2*pi into [0, 2*pi) (decelerating
///     to rest, still turning the same way).
///   Consequences: the angle is 0 at `s = 0` on both branches (continuous with rest); while
///   rising, the angle advanced per tick grows with `s`; while falling it shrinks. The phase
///   may jump on the tick full spin is reached and on the tick the fire level drops (one frame).
///   Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] double chaingunSpinAngle(PlayerState const& state, InventorySlot slot, TickPoint now);

// src/unbound/render/hud_bar_values.hpp -- weaponRowFill gains a first case:
/// \detail For `slot == snap.slots.current` whose weapon has a spin-up (`weaponSpinup(w) > 0`)
///   and `snap.slots.spin_ns > 0`: `spin_ns / weaponSpinup(w)` (0 rising to 1 while spinning up,
///   1 at full spin, falling while spinning down). Otherwise the existing rule (magazine reload or
///   cooldown). Clamped to [0, 1]. Pure.
[[nodiscard]] float weaponRowFill(PlayerState const& snap, std::uint8_t slot);
```

## Acceptance criteria

1. For each of chaingun S, M and L, with fire held from rest, the first round leaves on the tick at which `spin_ns` first equals `weaponSpinup(w)`, and not earlier. That is tick k = spin-up / 10 ms, counting the first held tick as 1.
2. After full spin is reached, an automatic chaingun fires at its cooldown as before.
3. When fire is released for n ticks at full spin and pressed again, the next round leaves after n ticks of renewed hold (spin-down at the spin-up rate, D2).
4. A slot switch away and back resets the spin to 0. The switched-to chaingun needs its full spin-up.
5. A spawn-held body's spin stays 0 while fire is held.
6. Every weapon other than the three chainguns fires exactly as before (`weaponSpinup == 0`, `spin_ns` stays 0, `spun_up` true).
7. An in-time authored `k_fire` of a chaingun on a tick where the server's spin is short of the spin-up is rejected with `k_gate_closed`. Prediction and server agree for a client that holds fire continuously, in the host and joined-client net tests.
8. `fire_held` is in `PlayerControls` and no longer in `PlayerIntents`. Keyboard, tutorial boss, scene viewer and test producers set it there. A latched click shorter than a tick still reaches the sim.
9. V held: `laserShown` becomes true on the 10th consecutive tick of `laser_held` and false on the first tick it is released. A tap shorter than 100 ms never shows a beam to any viewer, never points the left arm and never gives a ballistic mark.
10. A heavy switching to its large weapon (laser not latched off) shows the laser first on the 10th tick counted from the tick `switched_at + slotSwitchDuration` (that tick included), i.e. at `switched_at + slotSwitchDuration + k_laser_warmup_ns - 10 ms`, and not earlier. A large-weapon shot fired before that gets no ballistic aim. After that the aim applies exactly as before.
11. `nextLargeLaserOff` (the dumb-fire latch toggle on a V press on the large carrier) behaves as before: `laser_on` stays the raw key copy.
12. The ego's own beam and lasered-agent tube follow `laserShown(ego)` alone. `smallLaserPreviewOn`, `PreviewOverlayInputs::laser_on` and `PreviewFrame::laser_on` are gone.
13. Chaingun barrels are still at rest, turn visibly faster as the spin grows, turn at the old full-spin speed once spun up, and slow to rest after release. This holds in 3D and 2D, for every chaingun size, on every suit that can carry it.
14. The HUD weapon row of the current chaingun drops to 0 on the first held tick, fills to 1 over the spin-up, stays 1 while firing, empties over the spin-down and then shows the ordinary (full) fill.
15. Snapshot format 58 encodes and decodes `spin_ns`, `spin_rising`, `laser_warmup_ns` and `controls.fire_held` round-trip. An out-of-range `spin_rising` byte is rejected.
16. Kernel identity hash re-pinned. The scenario still fires a chaingun.
17. `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` pass. `scripts/dependency-graph.sh --check` passes with no new package edge.

## Test contract

- `weaponSpinup` (common): the three chainguns are > 0 and strictly increasing S < M < L, each a multiple of 10 ms. Every other `WeaponType` (iterate the catalogue) is 0. Do not pin the literal values.
- `fireGate`: `spun_up = false` with every other input open gives false. The rest of the classes are unchanged.
- `step()` spin rule (physics tests, built from `makeSpawnState`-style fixtures, equipped chaingun, a sequence of inputs). Expectations are stated as relations to `weaponSpinup(w)` and `k_physics_tick_ns`:
  - Rest, fire held: `spin_ns` grows by one tick per tick, capped at the spin-up. `spin_rising` true. First `FireEvent` on tick spin-up/tick, none before. Check S, M and L.
  - Released after full spin for n ticks, then held again: rounds resume after exactly n held ticks.
  - Released mid-spin: `spin_ns` decays by one tick per tick to 0 and never goes negative. `spin_rising` false.
  - Slot switch with fire held: spin restarts from 0 on the switch tick.
  - Non-spin-up weapon held: `spin_ns == 0` and `spin_rising == false` every tick, and fire timing is identical to before (compare with cooldown-only expectations).
  - Spawn-held body with fire held: spin 0.
  - Boundary: the tick at which spin equals the spin-up fires. The tick before does not.
- Authored path (`authored_actions_test`): an in-time `k_fire` for a chaingun whose server-side spin is below the spin-up yields an `ActionVerdict` `k_rejected`/`k_gate_closed`. The same action after the controls held `fire_held` for the full spin-up is applied. A late `k_fire` is not refused for spin.
- `laserWanted`:
  - small-carrier current: equals `look.laser_on`, independent of `large_laser_off`
  - large current: false while `large_laser_off`; false while `now - switched_at < slotSwitchDuration`; true after; true with no `switched_at`
- `nextLaserWarmup`:
  - wanted → prev + dt, capped at the warm-up (from 0 it reaches the cap after exactly 10 ticks)
  - not wanted → 0 from any value
- `laserShown`: false below the warm-up whatever `laser_on` says. At the warm-up it follows the large or small rule. Precondition violations: none beyond the slot index.
- `step()` laser: 9 ticks of `laser_held` → not shown; 10th → shown; release → not shown the same tick. A heavy switching to its large weapon → not shown before the draw finishes, shown on the 10th tick counting the tick the draw finishes.
- `ballisticAimApplies`: false when the warm-up is incomplete, all else true. Existing classes unchanged.
- `chaingunSpinAngle`:
  - 0 for a non-chaingun, for a non-current slot and for `spin_ns == 0`
  - in [0, 2π)
  - rising with small `s`: the angle equals ω·s²/(2S) mod 2π
  - consecutive ticks while rising from rest advance by non-decreasing amounts (compare unwrapped values for s ≪ S)
  - full spin matches the old formula
- `weaponRowFill`: current chaingun with `spin_ns = S/2` → 0.5; `spin_ns = 0` → the old rule; non-current slot → the old rule; non-spin-up weapon → the old rule.
- Serialization: round-trip of the new fields; a `spin_rising` byte of 2 is rejected; format version constant is 58 (only that it changed and decodes; do not pin the number in more than the existing format test does).
- Keymap/latched buffer: `KeyMapper` puts the fire level into `controls.fire_held`; `LatchedInputBuffer` latches it across a sub-tick click.
- Smoke: the existing host/joined-client net smoke (`//:smoke`) with a client that holds fire on a chaingun for a second: rounds arrive on the server, and the client's predicted `spin_ns` equals the server's at the same tick.
- Do not test: the CSV numbers themselves, the exact laser warm-up literal (use `k_laser_warmup_ns`), internal locals of `step()`, rendered pixels.

## Playtest steps

Settings: host with bots, `render_mode = 3d`, third person, `suit_model = mesh`; repeat 1-3 in 2D (`render_mode = 2d`).

1. **Spin-up per size.** Light with chaingun S, medium with M, heavy with L. Hold fire at a wall.
   - Correct: barrels start turning at once and visibly accelerate; the first tracer leaves after about ¼, ½ and ¾ s; the weapon-row bar fills over that time.
   - Wrong: an instant first shot, or barrels already at full speed.
   - Over-corrected: L feels sluggish enough that you would never pick it (note it; the number is the CSV's).
2. **Feathering.** At full spin, release for about ¼ s and press again.
   - Correct: fire resumes after about ¼ s, and the bar drops and refills by that much.
   - Then release fully: barrels coast to a stop, the bar empties, then shows full.
3. **Switch.** At full spin switch to another slot and back.
   - Correct: full spin-up again.
4. **Laser tap.** Medium with a small weapon. Tap V as fast as you can.
   - Correct: no beam, no pointing arm.
   - Hold V: the beam appears after a barely noticeable delay.
   - Wrong: a one-frame flash on a tap.
5. **Heavy large weapon.** Switch to chaingun L or the mortar.
   - Correct: the laser appears just after the gun is in position; a mortar shot fired during the draw flies dumb (no lob onto the mark), one fired after lobs onto the mark.
   - V still toggles dumb fire.
6. **Joined client.** Two machines. The joiner holds fire with a chaingun and taps and holds V.
   - Correct: the host sees the joiner's barrels spin up and the beam appear after the delay; no rubber-banding of the joiner's first rounds.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `unbound/common/weapon/spinup.hpp`, `weaponSpinup` in `weapon_table.hpp`, `//unbound/common:weapon` hdrs, test in `unbound/common/weapon/weapons.test.cpp` or a new `spinup_test.cc`. No behaviour change.
2. Move `fire_held` to `PlayerControls`: `agent_input.hpp`, `physics_world.cpp` (the automatic rule reads `input.controls.fire_held`), `keymap.cpp`, `latched_input_buffer.hpp`, `tutorial_boss.hpp`, `net_test_util.hpp`, `scene_script.cpp`, `serialization.cpp` (controls gain it, intents lose it), all tests. Bump `k_snapshot_format_version` to 58 here and document the controls change. The kernel hash is unchanged in this step (intents and controls are not in the hashed snapshot); if it does change, re-pin and say so in the commit.
3. Spin: `AgentSlots` fields, `FireGateInputs::spun_up`, the `step()` rule, serialization of the two fields (same format 58, extend its comment), the kernel scenario change and hash re-pin, physics, authored and serialization tests. Expect test fixtures that fire chainguns to need a held spin-up first; fix them by holding, never by weakening the rule.
4. Laser: `physics/wrist_laser.hpp` (+ `:types` hdrs). Move `largeCarrierCurrent`/`laserShown` out of `human_arm_pose.hpp` (include the new header there). Add the `AgentLook` field, the step rule, the `ballisticAimApplies` condition, the preview-overlay simplification, serialization, and the hash re-pin. Tests.
5. Presentation: `chaingunSpinAngle`, `weaponRowFill`, tests.

Parallelism: disjoint from PLAN-2d-capsule-world except that `render/renderer.cpp` calls `chaingunSpinAngle` (signature unchanged, so no conflict). Shares `animation/weapon_motion.hpp` with PLAN-large-weapon-rail, in different functions; run them sequentially or expect a trivial merge. Shares `render/hud_bar_values.*` with nothing else here.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`wrist_laser.hpp` in physics:types; animation already depends on it).
- [x] Simulation invariants hold (spin and warm-up are integer ns advanced by the tick; no wall clock; `now` is the tick).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
