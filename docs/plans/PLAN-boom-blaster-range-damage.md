# PLAN-boom-blaster-range-damage: boom blaster reaches 35 m and always deals 10 % of its push as damage

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "boom blaster needs a popup in tutorial to teach it and needs 10m more range in game, 10% damage can be fixed (remove tuning flag)" (the popup half is PLAN-tutorial-course-tweaks)
Concept sources: guidance/unbound - numbers - weapons.csv row ",boom blaster,l,expanding fast shockwave,250,medium,medium,special,energy,""heavy armor only, fades and grows with distance, exceptional knockback"",,"; guidance/unbound - weapons - public summary.csv boom blaster ("special slowly expanding projectile of pure knockback"); guidance/deviation-boom-blaster-push-only.md (accepted: push with no damage by default, `shockwave_damage_percent` server rule, wave 150 mm -> 1 650 mm at 25 m). This plan changes what that deviation describes; the developer rewords it (text under Design). Decided with the developer: +10 m by a longer lifetime at the same speed and the same growth per metre; the server key goes, 10 % becomes a weapon-row constant.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

In playtests the boom blaster was too short to matter, and the `shockwave_damage_percent` server knob was only ever a tuning aid. The wave now flies 35 m instead of 25 m and grows at the same rate per metre, so it is bigger at its end. Every push deals 10 % of the blunt damage rule's hitpoints for its impulse, fixed in the weapon row. The server key, its match-rule plumbing and its `k_sim_rules` byte go away, so one rule holds everywhere.

## Scope

- In:
  - Boom blaster weapon row `lifetime` 360 ms -> 504 ms (`unbound/common/weapon/weapons.hpp`); `Shockwave` row `range` 25 000 -> 35 000 mm, `end_radius` 1 650 -> 2 250 mm (same growth per mm: (1650 - 150) / 25 000 = 0.06; 150 + 0.06 x 35 000 = 2 250).
  - `Shockwave::damage_percent` (new field, boom blaster 10); `applyShockwavePushes` deals `llround(damage_percent / 100 * bluntHitpoints(J))` per push through the existing damage path.
  - Remove `shockwave_damage_percent` everywhere: `SessionRules`, `ModeRules`, rules/match settings, `GameClient::setMatchOverride`'s parameter, the `k_sim_rules` payload byte, `GameServer`/`GameHost`/session plumbing, the config descriptor and `GameConfig` field, the `configs/*.server.cfg` lines.
  - Kernel identity hash rewritten; `k_replay_format_version` 2 -> 3 (recorded `k_sim_rules` payloads change shape).
- Out (non-goals and follow-ups):
  - The tutorial popup: PLAN-tutorial-course-tweaks.
  - Including the boom blaster in the TTK readout (`kinematics/weapon_ttk.hpp` exempts it) or the rating (`game/weapon_rating.hpp` exempts it): unchanged; follow-up if wanted.
  - `peak_impulse`, `recoil_impulse`, `energy_cost`, `start_radius`, cooldown, launch speed: unchanged.
  - Impaler tuning ("in the works"): not here.
  - Editing `guidance/` (human-owned): the developer does it.

## Current state

- `unbound/common/weapon/weapons.hpp` ~line 382: boom blaster row, `launch_speed = 69'444 * mm / s`, `lifetime = 360'000'000 * ns` (69 444 x 0.36 = 24 999.8 mm).
- `unbound/common/weapon/shockwave.hpp`: `struct Shockwave {start_radius, end_radius, range, peak_impulse, recoil_impulse, energy_cost}`; boom row {150, 1 650, 25 000 mm, 8e6, 2e6 kg mm/s, 800}; `static_assert`s: range = launch speed x lifetime within 1 mm, and gap-free `end_radius >= k_shockwave_gap_free_factor (0.64) x range x k_shockwave_ring_tan (0.1)`. At 35 m: 0.64 x 35 000 x 0.1 = 2 240 <= 2 250, so it holds.
- `src/unbound/physics/shockwave.{hpp,cpp}` `applyShockwavePushes(..., SessionRules const& rules, ...)`: the push; `if (rules.shockwave_damage_percent == 0) continue;` then `damageLands(owner, owner_team, agent, rules.friendly_fire)`, `share * bluntHitpoints(impulse)`, `applyDamage`, `DamageEvent`. `\pre rules.shockwave_damage_percent <= 100`.
- `shockwave_damage_percent` users (grep): `unbound/state/rules.hpp` (`SessionRules`, unserialized, re-applied after `applySnapshot`), `unbound/game/game_mode.hpp` (`ModeRules`), `src/unbound/physics/world_step.cpp:177` (copied prev -> next), `rules/match.{hpp,cpp}`, `server/game_server.cpp:146`, `server/game_host.{hpp,cpp}` (k_sim_rules build), `net/messages.{hpp,cpp}` (`SimRules` byte after friendly_fire; decode range check), `client/game_client.{hpp,cpp}` (`setMatchOverride(bool, uint8_t)` and its stored copy), `app/session.cpp` (~608-614, 2509, 2532, 2852), `app/session_feed.cpp:36`, `config/game_config.{hpp,cpp}`, `config/game_config_fields.cpp:493`, `configs/default.server.cfg`, `configs/tester.server.cfg`, `configs/tester2.server.cfg`; tests: `config/game_config_test.cc`, `net/messages_test.cc`, `net/net_session_test.cc`, `physics/shockwave_test.cc`, `physics/boom_blaster_smoke_test.cc`.
- `replay/stream_memory.cpp` records `k_sim_rules` into replays; `replay/replay_format.hpp` `k_replay_format_version = 2`.
- Versions (STATUS): snapshot 68 (not affected: `SessionRules` is not serialized), kernel hash `0x22c65c65abb62f51`.
- STATUS "Weapons" boom blaster bullet ("25 m", "no hitpoints unless `shockwave_damage_percent`"), "Game modes" server key list, "Simulation core" re-applied rules list; PLAYTEST.md mentions the key. The orchestrator updates these docs on landing.

## Design

- Data (`unbound/common/weapon/shockwave.hpp`, a leaf): add `std::uint8_t damage_percent = 0;` to `Shockwave` with Doxygen; the boom row sets 10 (developer). Extend `everyShockwaveRowIsConsistent` with `damage_percent <= 100`. Change the struct `\brief` sentence about push to name the damage share. Row: `.range = 35'000.0 * mm`, `.end_radius = 2'250.0 * mm`. Weapon row: `.lifetime = 504'000'000 * ns` (69 444 x 0.504 = 34 999.8 mm, within the 1 mm assert).
- Algorithm (`physics/shockwave.cpp`): read the part's row with `extension<weapon::Shockwave>(part.spawn.weapon)` (the impulse arrives precomputed in the sweep, `sweep.impulse`, so the lookup is new in this file; `unbound/common/extension.hpp`, already a dep through `shockwave.hpp`) and replace the session check by `if (row.damage_percent == 0) continue;`, the share by `row.damage_percent / 100.0`. `damageLands` keeps reading `rules.friendly_fire`. Everything else (shield first, `DamageEvent` fields, self always lands, no flag drop) stays.
- Removal: delete the field and its plumbing in every file listed under Current state. `SimRules`/`k_sim_rules` payload becomes phase, friendly_fire (one byte each); its decoder rejects a payload of any other length as it does today for a short one (keep the existing error style). `GameClient::setMatchOverride(bool friendly_fire)`. Config: drop the descriptor row, the `GameConfig` field and the three `.cfg` lines; the default-config test then sees every remaining key.
- Versions: kernel hash: run `//src/unbound/physics:kernel_identity_test`, take the reported hash, write it in `kernel_identity_test.cc`. `k_replay_format_version` 3. No snapshot bump (no serialized field changes).
- Wording the developer puts into `guidance/deviation-boom-blaster-push-only.md` (the planner does not edit `guidance/`). Keep the first line, the CSV line and the `Confirmed by` line format; replace the title and the Code/Why lines: "# The boom blaster mostly pushes, and its wave grows fast" / "Code: every push also deals 10 % of the blunt hitpoints of its impulse (`Shockwave::damage_percent`), and the wave grows fast with distance (part radius 150 mm at the muzzle to 2 250 mm at 35 m); where: `unbound/common/weapon/shockwave.hpp`" / "Why: the developer's backlog (\"no damage per se but a lot of knockback\"; playtest: 10 % damage fixed, 10 m more range), and \"expanding fast shockwave\" from the numbers row". The info page check (`//src/unbound/serve:info_page`) needs only the CSV pin, which stays.

### Public API sketch

```cpp
// unbound/common/weapon/shockwave.hpp
/// \brief The push wave of a shockwave weapon: each of its parts (one round per pellet) grows
///   linearly from `start_radius` at the muzzle to `end_radius` at `range` of nominal flight; a
///   part's push of a target it reaches at nominal distance `d` is `peak_impulse / pellets *
///   (1 - d / range)` and deals `damage_percent` % of that push's blunt hitpoints; the shooter
///   gets `recoil_impulse` backward along the aim once per shot; a shot costs `energy_cost` of
///   the shooter's energy.
struct Shockwave {
    MilliMeterF64 start_radius = 0.0 * mm;
    MilliMeterF64 end_radius = 0.0 * mm;
    MilliMeterF64 range = 0.0 * mm;
    MomentumF64 peak_impulse = 0.0 * kg * mm / s;
    MomentumF64 recoil_impulse = 0.0 * kg * mm / s;
    I32 energy_cost = 0;
    /// \brief Share (0..100) of `bluntHitpoints(push impulse)` each push deals; 0 = push only.
    std::uint8_t damage_percent = 0;
};

// src/unbound/physics/shockwave.hpp (applyShockwavePushes; only the changed sentences)
/// \brief ... Its velocity gains `J / suit mass` along `shockwavePushDirection(v, w, c)`, ...
///   When the part's `weapon::Shockwave::damage_percent > 0` the push also deals
///   `llround(damage_percent / 100 * bluntHitpoints(J))` hitpoints through `applyDamage` (shield
///   first, at `now`) where `damageLands(p.spawn.owner, p.spawn.owner_team, agent,
///   rules.friendly_fire)` (self always lands); when hitpoints are removed `damage_out` gets a
///   `DamageEvent` {...unchanged...}. At 0 no hitpoints, no `DamageEvent`. ...
/// \pre every agent's suit mass > 0; `now` the tick being stepped (`>=` every part's
///   `spawn_timestamp`); every element of `late_sweeps` has its round's `spawn_timestamp <= tick
///   < now`.
void applyShockwavePushes(/* signature unchanged */);

// src/unbound/client/game_client.hpp
/// \brief Re-applies the host's match rules after every applySnapshot: `SessionRules::
///   friendly_fire`.
void setMatchOverride(bool friendly_fire);

// src/unbound/net/messages.hpp (SimRules / k_sim_rules)
/// \brief k_sim_rules payload: phase, friendly_fire (0/1), one byte each. Decode throws on a
///   payload of any other length or a friendly_fire byte above 1.
```

## Acceptance criteria

- `rg -n shockwave_damage_percent src unbound configs` finds nothing.
- A boom blaster part travels its row's range (launch speed x lifetime) and then expires; the range is 10 m more than before; the part radius at range equals the row's `end_radius`, which keeps the old growth per metre.
- A boom blaster push on an enemy deals `llround(damage_percent / 100 * bluntHitpoints(J))` hitpoints, shield first, with a `DamageEvent` of weapon `k_boom_blaster`, for every suit (light, medium, heavy); a teammate with friendly fire off gets the push and no damage; the shooter's own rebound push damages the shooter.
- No other weapon's behaviour changes (`stepWorld` tests of other weapons unchanged; only the kernel hash literal changes).
- `k_sim_rules` round-trips phase and friendly_fire; a payload with a third byte is rejected.
- A dedicated server and a joined client agree on boom blaster damage without any rule message about it (the joined client predicts the same hitpoints from the row).
- `k_replay_format_version` = 3; kernel hash updated from the test's report.
- `tools/run_tests.sh` and the four merge gates green.

## Test contract

- `Shockwave` row (`unbound/common/weapon/shockwave_test.cc` or `static_assert`s): the consistency checks hold; `damage_percent <= 100`. Do not pin 10, 35 000 or 2 250.
- `applyShockwavePushes` (`physics/shockwave_test.cc`), classes: enemy hit (damage equals the formula with the row's `damage_percent` and `bluntHitpoints` of the applied impulse; compute both in the test); teammate, friendly fire off (push, no damage, no event); teammate, friendly fire on (damage); shooter hit by its own rebound (`bounces >= 1`, damage lands); spawn-held agent (untouched); a shield that absorbs all (event with `shield_blocked`); a test-local row with `damage_percent` 0, if the test can inject one; otherwise skip that class. Replace every case that set `rules.shockwave_damage_percent`.
- Range (`physics/boom_blaster_smoke_test.cc`): a part fired across flat ground expires at the row's range (nominal flight, within one tick's travel), and a target just inside the old range gets a smaller push than a target nearer the muzzle, following `1 - d / range`. Name the relation, not the numbers.
- `k_sim_rules` (`net/messages_test.cc`): round-trip of both fields; a three-byte payload throws; a friendly_fire byte of 2 throws.
- `net_session_test.cc`, `game_config_test.cc`: drop the percent cases; nothing replaces them.
- Kernel identity: the hash literal comes from the test's own report.
- Do not test: the lifetime literal, the growth constant, the 10 % value, wording.
- Smoke: `boom_blaster_smoke_test` exercises fire -> push -> damage through `stepWorld`.

## Playtest steps

- P-WPN: local play on `testbed`, heavy with boom blaster, two bots (`/bot spawn`): shoot a bot at about 30 m. Correct: it is pushed (weaker than up close) and loses a little shield; the kill feed credits the boom blaster if it dies. Wrong: no push at 30 m, or damage like a disc. Shoot at 40 m: no effect.
- P-WPN: same, boom-jump (shoot straight down at your feet): you fly up and lose a little shield/armour. Over-corrected: a boom jump costs more than about a tenth of the shield.
- P-NET: `./play --host` + a second client `--connect`: the joiner's boom blaster hits show the same damage on both screens (scoreboard damage column equal on both).

## Sequencing

1. Data: `Shockwave::damage_percent`, the boom row's range, end radius and damage, the weapon row's lifetime, consistency assert. Then `physics/shockwave.cpp` reads the row (keeping the session field for now, ignored), tests updated, kernel hash rewritten. Builds alone.
2. Removal: `SessionRules`, `world_step.cpp` copy, `ModeRules`, rules/match, server, host, net messages, client, app session, config field and `.cfg` lines, their tests; `k_replay_format_version` 3. Builds alone (one commit, the field is gone in all places at once).

Disjoint from PLAN-playtest-ui-quick and PLAN-attach-hum. PLAN-tutorial-course-tweaks reads `Shockwave::range` only, so either order works. PLAN-render-fps-cap touches `config/game_config*.{hpp,cpp}` too (different fields; trivial merge).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
