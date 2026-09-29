# PLAN-numpad-loadouts-and-flag-unearth: Numpad 1–9 pick a saved loadout (with a notice); floor blasts unearth a planted flag again

Status: ready
High pair: no
Backlog source: developer request in the planning session 2026-09-29 (no backlog file):
> a) putting a default key to selecting loadout 1-9 on numpad 1-9 (with text message that loadout <loadoutname> was selected) plus a fix that makes sure that the impuls to unearth the flag is met by a small disc launchers blast near the bottom of the flag (then, all grenades and heavier weapons should automatically also be able while chainguns lack the momentum

and, on the thresholds: "the numbers sound fine but I was not able to move the flag up in the playtest, so investigate instead of changing the limits".
Closes: docs/ISSUES.md "Flag-blast-push leftovers" (a) (DEVELOPER CALL D13, PLAYTEST 802) and (b) (`k_flag_com_height_mm` dead in production); answers "Flag-as-projectile leftovers" (d)'s "is the centre-of-mass unearth point right" (yes, for the planted lift).
Concept sources: none. Blast values come from `unbound/common/weapon/explosion.hpp` `k_explosion_extensions`; the flag body mass (10 kg) from `unbound/common/weapon/projectiles.hpp` (`k_flag` row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

1. Nine new rebindable input bindings, `bind_loadout_1` … `bind_loadout_9`, default Keypad 1 … Keypad 9. Each picks that saved loadout for your next spawn from anywhere in play, not only from the map screen. An amber on-screen notice confirms the pick: `Loadout <name> selected`.
2. A disc blast near the bottom of a planted flag unearths it again. Every weapon that explodes then does too. A chaingun never does, because its rounds have no blast.

## Scope

- In:
  - A: nine `Binding` fields (input domain) with defaults `Keypad 1` … `Keypad 9`.
  - A: a key-down handler in `main.cpp` that calls the existing `choose_loadout_by_index(i)`.
  - A: the notice `Loadout <name> selected`, shown for every saved-row pick that is accepted (Numpad, the map-screen digit keys 1–9, the map-screen panel). It is drawn under the time-scale label, holds for 2 s and then fades over 1 s.
  - B: the push that judges and launches an unearth aims from the blast centre at the flag's centre of mass (`base + (0,0,k_flag_com_height_mm)`). Its magnitude is unchanged (nearest-point distance, same falloff, mass and `k_flag_impulse_scale`).
- Out (non-goals and follow-ups):
  - Re-equipping the live body. A pick only sets `pending_loadout`; the developer decided this.
  - Any change to `k_flag_unearth_min_delta_mm_s` or `k_flag_unearth_min_lift_mm_s`. The developer said to investigate the cause, not change the limits.
  - Any change to the push on a flying flag (`applyExplosionForce` still calls `flagBlastVelocityDelta` at the nearest point).
  - Direct hits on a planted flag (they still do nothing).
  - A refusal message when `suitAllowedForTeam` rejects the pick (see follow-ups).
  - Adding the nine bindings to the key-picker walkthrough.
  - The notice for the loadout screen's own Select or its 1–9 row keys. The screen is modal and shows the row itself.

## Current state

### Investigation: why a floor blast cannot lift a planted flag

The cause is the direction of the push, not its size. `unearthPlantedFlags` (`src/unbound/physics/flag_step.cpp:300`) sums `flagBlastVelocityDelta` (`src/unbound/physics/flag_hit_volume.cpp:93`). Since PLAN-flag-blast-push, that push points from the blast centre to the nearest point of the hit volume. The hit volume is the pole capsule from the base to 3 m, plus the patch in the top metre.

- A disc explodes at its projectile centre (`world_step.cpp:536`, `explosion.position = p.position`). That centre is above the ground, beside the pole, or touching the pole capsule (a planted flag is a static obstacle for rounds).
- For any such centre, the nearest pole point is at the same height. The push is then exactly horizontal (or "across the pole" when the centre touches the volume), so `sum.z` is about 0.
- `sum.z` therefore always fails `k_flag_unearth_min_lift_mm_s`, whatever the magnitude.
- Only a blast below the pole base, or below and outboard of the patch's lower corner, gives lift. That matches PLAYTEST 802's "the one under the patch pops it out".

The thresholds are not the problem. With the flag's 10 kg mass, a disc gives up to 40 m/s at d = 0 (4,000,000 kg·mm/s × 0.1 / 10 kg). At 1 m from the pole axis on the base level (d = 960 mm), aiming the same magnitude at the centre of mass gives:

| Weapon | Push (m/s) | Lift (m/s) |
|---|---|---|
| Disc (S/M/L) | ≈31.5 | ≈28 |
| Explosive grenade or mine | ≈6.7 | ≈6.0 |
| Shock grenade or mine | ≈3.36 | ≈3.0 |
| Explosive impaler | ≈3.40 | ≈3.04 |

All of these clear 3.0 / 2.0 m/s. Mortar, thumper, grenade launchers and impulse payloads are higher. The chaingun has no `weapon::Explosion` row, so it is skipped. These are planning numbers for the developer; do not test them.

### Code touched

- `src/unbound/physics/flag_hit_volume.hpp/.cpp` (`:sim`): `nearestFlagPoint`, `flagBlastVelocityDelta`. The `.cpp` already includes `unbound/game/flag.hpp`.
- `src/unbound/physics/flag_step.hpp/.cpp`: `unearthPlantedFlags`. Its `\detail` currently documents the sideways-only rule.
- `unbound/game/flag.hpp:79-85`: `k_flag_com_height_mm` (2000 mm), documented as "no longer read".
- `src/unbound/physics/flag_step_test.cc:2168-2360`: the unearth tests. Their helper `documentedPush` recomputes the nearest-point direction.
- `src/unbound/config/game_config.hpp:352-365` (bindings), `game_config_fields.cpp:378-388` (input `BindingField`s), `configs/default.input.cfg:57-64`.
- `src/unbound/app/key_picker.hpp:59-71`: `keyPickerExtras` documents which default-bound bindings the walkthrough skips. `key_picker_test.cc:95-100` enforces that list.
- `src/unbound/app/main.cpp`:
  - `choose_loadout` / `choose_loadout_by_index` (1225-1234). `choose_loadout` returns early and silently when `!suitAllowedForTeam`.
  - The map-screen digit handler (2034-2041), gated by `funnelInputLive`.
  - `resolveBinding` block (466-478), scancode arrays (390-404), `chat_input_open` (890).
  - `drawTimeScaleLabel` (235-249) and its call (3251-3254).
- `src/unbound/app/loadout_config.hpp`: `loadoutName(config, i)` returns the row's `name`, or "Loadout i" when that is empty.

## Design

### Part B: planted-flag lift (sim; pure, deterministic)

- Add a new free function `plantedFlagBlastVelocityDelta` in `flag_hit_volume.hpp/.cpp`, next to `flagBlastVelocityDelta`. It adds no new dependency edge: `flag.hpp` is already included by the `.cpp`, and the header only needs the types it already uses.
- `unearthPlantedFlags` calls `plantedFlagBlastVelocityDelta` instead of `flagBlastVelocityDelta`. Everything else stays: the within-radius filter against `nearestFlagPoint`, the summing, both thresholds, the first-owner rule, the rounding to mm/s and `keep_return_timer`.
- The launch velocity is the summed COM-aimed push, so the flag flies up and away from the blast.
- Replace the doc of `k_flag_com_height_mm` in `unbound/game/flag.hpp` with: "Height of a flag's centre of mass above its pole base. It is the point the unearth push on a planted flag aims at (`plantedFlagBlastVelocityDelta`); a flying flag's push stays at the nearest hit-volume point. Engineering value (the patch and T-bar sit in the top metre of the 3 m pole)." The value stays 2000 mm.
- No wire or snapshot change: `WorldState` has no new fields, and the client predicts through the same pure function.

### Part A: numpad loadout picks (client shell only)

**New header-only library `//src/unbound/app:loadout_notice`**
- File `src/unbound/app/loadout_notice.hpp`, no deps. Test `loadout_notice_test` (gtest).
- Constants `k_loadout_notice_hold_s = 2.0` and `k_loadout_notice_fade_s = 1.0`. These are engineering choices, of the same order as the match banner's.

**Config**
- In `GameConfig`, after `bind_time_pause`, add `Binding bind_loadout_1{"Keypad 1", ""};` … `Binding bind_loadout_9{"Keypad 9", ""};`.
- Comment: "PLAN-numpad-loadouts-and-flag-unearth: pick saved loadout i for the next spawn from anywhere in play (map screen, watching, alive)."
- Add nine input `BindingField` rows in `game_config_fields.cpp` and nine lines in `configs/default.input.cfg`. `configs/tester.input.cfg` and `le-testeur.input.cfg` stay unchanged; missing keys take the defaults.

**Key picker**
- Extend the `keyPickerExtras` `\detail` with "…, minus the nine loadout picks `bind_loadout_1` … `bind_loadout_9` (PLAN-numpad-loadouts-and-flag-unearth)".
- Insert the nine keys into `walkthrough_keys` in `key_picker_test.cc`.

**`main.cpp`**
1. Add `SDL_Scancode loadout_pick_keys[9][2];`. In the `resolveBinding` block, call `resolveBinding(config.bind_loadout_<i>, loadout_pick_keys[i-1])` for i = 1..9.
2. `choose_loadout` returns `bool`: false when `suitAllowedForTeam` refuses, true otherwise. Its behaviour is unchanged; existing callers ignore the result.
3. `choose_loadout_by_index(i)`: when `choose_loadout` returns true, set the notice:
   - `loadout_notice = LoadoutNotice{unbound::app::loadoutSelectedText(unbound::app::loadoutName(config, i)), std::chrono::steady_clock::now()}`.
   - `LoadoutNotice` is a local struct in `main.cpp`: `std::string text; std::chrono::steady_clock::time_point shown_at;`, held in a `std::optional`.
4. New handler, placed right after the map-screen digit handler, with this gate:
   - `!keyPickerOpen(key_picker) && !tutorial_active && !config_menu.open && !loadout_screen.open && !chat_input_open && app_mode != AppMode::k_connecting && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat`
   - Then, for i = 1..9: `if (matchesBinding(event.key.scancode, loadout_pick_keys[i-1])) choose_loadout_by_index(i);`
   - There is no `funnelInputLive` gate: this works alive in play, on the map screen and while watching.
   - The tutorial is excluded because the director owns its loadouts, same as the digit keys.
   - The top-row digit handler is untouched. Keypad scancodes (`SDL_SCANCODE_KP_1`…) are distinct from `SDL_SCANCODE_1`… and do not depend on NumLock, so the two never collide.
5. Drawing, next to the `drawTimeScaleLabel` call:
   - `age_s = duration<double>(frame_start - shown_at).count()` clamped at ≥ 0, then `alpha = loadoutNoticeAlpha(age_s)`.
   - When `alpha > 0`, call `drawLoadoutNotice(text, alpha)`; otherwise reset the optional.
   - `drawLoadoutNotice` is a new anonymous-namespace function beside `drawTimeScaleLabel`. It uses the same foreground draw list, horizontal centring and amber `k_time_scale_label_color` with the alpha channel scaled by `alpha`.
   - Its top edge is `k_time_scale_label_top_px + ImGui::GetTextLineHeightWithSpacing()`. It sits on its own row whether or not the time-scale label shows, so they never overlap. It works at 720p and 1080p because it is centred and one line high.
6. Add `":loadout_notice"` to the `main` binary's deps.

### KEYS.md impact (orchestrator, on write-back)

Add a row to the rebindable table:

> Loadout pick 1–9 for the next spawn (anywhere in play: alive, map screen, watching; not in the tutorial or with a menu, the loadout screen or chat open); shows "Loadout <name> selected" | `bind_loadout_1` … `bind_loadout_9` | Keypad 1 … Keypad 9

### Public API sketch

```cpp
// src/unbound/physics/flag_hit_volume.hpp

/// \brief The velocity change, in mm/s, a blast gives a PLANTED (`k_dropped`) flag standing at pole
///   base `base`, as `unearthPlantedFlags` judges and launches it (PLAN-numpad-loadouts-and-flag-
///   unearth): the magnitude of `flagBlastVelocityDelta`, aimed at the flag's centre of mass.
/// \pre `hasExtension<weapon::Explosion>(explosion.source_weapon)` (see `explosionRadius`).
/// \detail Magnitude: exactly `magnitude(flagBlastVelocityDelta(explosion, scaled_peak_impulse,
///   base))`. It is measured from `nearestFlagPoint(base, centre)` with the same linear falloff,
///   `k_flag` body mass and `k_flag_impulse_scale`, and it is zero (the zero vector) when
///   `explosionRadius(explosion) <= 0` or the nearest point is at or beyond the radius. Direction:
///   `normalize(com - centre)` with `com = base + (0, 0, k_flag_com_height_mm)` and `centre` the
///   blast position; `+z` when `centre` is within 1 mm of `com`. So a blast below the centre-of-
///   mass height has a positive z component, one level with it (and farther than 1 mm) has none,
///   and one above it has a negative one. The horizontal component always points from the blast
///   toward the pole axis side away from it (away from the blast). Translation invariant in
///   (`base`, blast position) together. Pure.
[[nodiscard]] Vec3d plantedFlagBlastVelocityDelta(Explosion const& explosion,
                                                  MomentumF64 scaled_peak_impulse,
                                                  Vec3<Length> const& base);
```

```cpp
// src/unbound/physics/flag_step.hpp -- changed contract of the existing declaration

/// \brief Unearths planted (`k_dropped`) flags pushed by this tick's blasts. Per `k_dropped` flag,
///   with `base` its `position` (the pole base), the push is summed over every event of
///   `explosions` whose `weapon` has a `weapon::Explosion` with `radius > 0` and whose centre lies
///   strictly within that radius of `nearestFlagPoint(base, centre)` (physics/flag_hit_volume.hpp):
///   each such event adds `plantedFlagBlastVelocityDelta(explosion, peak_impulse * push / 100,
///   base)`, `explosion` at the event's position with the event's weapon as source, `peak_impulse`
///   and `push` that weapon's `weapon::Explosion`. A sum whose magnitude is
///   `>= k_flag_unearth_min_delta_mm_s` and whose z component is `>= k_flag_unearth_min_lift_mm_s`
///   launches the flag through `launchFlagProjectile` at its `position` with that sum as velocity
///   (rounded to mm/s), owner the first contributing event's `owner`, keeping the return timer.
///   Every other flag, and a planted flag whose sum misses either threshold, is untouched. No
///   event is emitted.
/// \pre `next->flags.size() < 2^30`.
/// \detail The magnitude is the one `applyExplosionForce` gives a free `k_flag` body (same
///   nearest-point distance, falloff, push percent, mass and `k_flag_impulse_scale`, no cap). The
///   direction differs: a planted flag is pushed toward its centre of mass, a flying one at the
///   nearest volume point. Therefore:
///   - A blast below the centre-of-mass height lifts the flag up and away from the blast.
///   - Every `disc_launcher_s`/`_m`/`_l` blast whose centre is within 1 m horizontally of the pole
///     axis and between the pole base and 0.5 m above it unearths the flag on its own.
///   - A blast level with or above the centre of mass never unearths it on its own.
///   - An event whose weapon has no `weapon::Explosion` (a chaingun, a bullet) never contributes.
///   The thresholds compare against the scaled sum. Pure over its inputs; no flags or no
///   explosions is a no-op. Direct hits never move a planted flag: a planted flag has no
///   projectile, so neither the agent nor the pair pass moves it (it is a static obstacle for
///   flying rounds, see `resolveProjectileCollisions`).
void unearthPlantedFlags(WorldState* next, std::vector<ExplosionEvent> const& explosions);
```

```cpp
// src/unbound/app/loadout_notice.hpp  (header-only, no deps)
// The on-screen confirmation of a saved-loadout pick (PLAN-numpad-loadouts-and-flag-unearth):
// its text and its fade. main.cpp owns when it starts and where it draws.
namespace unbound::app {

/// \brief Seconds the notice stays fully opaque after the pick. Engineering value.
inline constexpr double k_loadout_notice_hold_s = 2.0;
/// \brief Seconds of the linear fade that follows the hold. Engineering value.
inline constexpr double k_loadout_notice_fade_s = 1.0;

/// \brief The notice text for a pick of the loadout named `name`: exactly
///   `"Loadout " + name + " selected"` (no quotes, no trailing punctuation; `name` verbatim,
///   empty allowed and giving `"Loadout  selected"`).
[[nodiscard]] std::string loadoutSelectedText(std::string_view name);

/// \brief The notice's opacity `age_s` seconds after the pick: 1 for `0 <= age_s <=
///   k_loadout_notice_hold_s`, then linear from 1 to 0 over the next `k_loadout_notice_fade_s`
///   (`1 - (age_s - hold) / fade`), 0 from `hold + fade` on. Monotonically non-increasing in `age_s`
///   and always in [0, 1].
/// \pre `age_s >= 0` and finite (callers clamp a negative age to 0).
[[nodiscard]] float loadoutNoticeAlpha(double age_s);

}  // namespace unbound::app
```

```cpp
// src/unbound/config/game_config.hpp -- nine new input-domain fields
Binding bind_loadout_1{"Keypad 1", ""};  // … through
Binding bind_loadout_9{"Keypad 9", ""};
```

The new config keys `bind_loadout_1` … `bind_loadout_9` are part of the contract. They live in `ConfigSection::k_input`, and their default primary is `Keypad <i>` with an empty secondary.

## Acceptance criteria

1. With the default config, pressing Keypad i (i = 1..9) in play sets `pending_loadout` to `loadoutFromConfig(config, i)` and `pending_loadout_index` to i. This holds while alive (the live body is unchanged), on the map screen and while watching. The next spawn uses that loadout.
2. The same press does nothing:
   - in the tutorial;
   - with the settings menu, the key picker, the loadout screen or the chat input open;
   - while connecting;
   - on a key repeat.
3. Every accepted saved-row pick (Keypad i, map-screen digit i, map-screen panel row i) shows `Loadout <loadoutName(config, i)> selected` in amber, centred, one text row below the time-scale label's top. It is fully opaque for 2 s and gone after 3 s. A newer pick restarts it with the new name. A pick that `suitAllowedForTeam` refuses shows nothing and changes nothing.
4. The nine bindings are rebindable in the settings menu like any other input binding, are written in `configs/default.input.cfg`, and are not asked for by the key-picker walkthrough.
5. Every `disc_launcher_s`, `_m` and `_l` blast whose centre is within 1 m horizontally of a planted flag's pole axis and between its pole base and 0.5 m above it unearths the flag. The flag leaves with vz > 0 and a horizontal velocity pointing away from the blast.
6. A blast level with the centre of mass beside the pole still does not unearth, and the existing test `AStrongSidewaysPushWithTooLittleLiftDoesNothing` still passes unchanged.
7. `plantedFlagBlastVelocityDelta`'s magnitude equals `flagBlastVelocityDelta`'s for every input, and both limits are unchanged.
8. An `ExplosionEvent` whose weapon has no `weapon::Explosion` row (e.g. a chaingun) never unearths a planted flag.
9. The push on a flying (`k_flying`) flag is unchanged. Every existing `flagBlastVelocityDelta`/`applyExplosionForce` test passes unchanged.
10. `k_flag_com_height_mm` is read in production (by `plantedFlagBlastVelocityDelta`), and its doc says so.

## Test contract

Do not test the constants' values: 2 s / 1 s, 3000 / 2000 mm/s, 2000 mm, the weapon rows or the flag mass. Do not test the draw position, colour, or `main.cpp` internals; the playtest covers those. The only literals that are contracts are the text shape, the key names `bind_loadout_<i>` / `Keypad <i>`, and the 1 m / 0.5 m disc band from the `unearthPlantedFlags` doc.

**`loadoutSelectedText`**
- A plain name, a name with spaces, an empty name: the result equals `"Loadout " + name + " selected"`.

**`loadoutNoticeAlpha`**, with hold and fade read from the constants:
- Classes: 0; inside the hold; exactly `hold` (1); inside the fade (strictly between 0 and 1, and it equals `1 - (age - hold) / fade`); exactly `hold + fade` (0); beyond (0).
- Monotonic non-increasing over a sampled sweep.
- A negative age is a precondition violation (undefined); do not test it.

**Config (`game_config_test`)**
- For i in 1..9, `GameConfig{}.bind_loadout_<i>.primary == "Keypad <i>"` and the secondary is empty.
- Each key `bind_loadout_<i>` is a `BindingField` in `ConfigSection::k_input`.
- A config file with `bind_loadout_3 = K` parses into `bind_loadout_3.primary == "K"`.

**Key picker (`key_picker_test`)**
- The existing "every default-bound input binding is asked or explicitly excluded" check holds, with the nine exclusions added.

**`plantedFlagBlastVelocityDelta`**, with blasts from the table's weapons and `scaled_peak_impulse` built as `unearthPlantedFlags` documents:
- Magnitude equals `magnitude(flagBlastVelocityDelta(...))` for blasts:
  - below the base;
  - beside the pole at base height, at COM height and above it;
  - beside the patch;
  - inside the pole;
  - at the radius boundary (both zero).
- Direction is parallel to `com - centre` (within 1e-6 relative).
- Sign of z: > 0 below COM height, ≈ 0 level with it, < 0 above it.
- A blast within 1 mm of `com` gives `+z`.
- At or beyond the radius from the nearest point gives the zero vector.
- Translation invariance: shifting the base and the blast by the same vector gives the same result.

**`unearthPlantedFlags`**
- Unearths, flag `k_flying`, `launches + 1`, return timer kept, owner is the first contributing event's:
  - one disc (each of S/M/L) at base height 1 m from the axis;
  - one at 0.5 m above the base, 1 m from the axis;
  - one on the axis at the base.
- The launch velocity equals the documented sum (update the helper `documentedPush` in `flag_step_test.cc` to aim at the COM), with z > 0 and a horizontal part pointing away from the blast.
- A disc level with the COM beside the pole: no unearth (existing test).
- An event with `WeaponType::k_chaingun_s` (no `Explosion` row) placed at the pole base: flag untouched, no projectile.
- Only `k_dropped` flags react (existing test). The within-radius boundary tests below the bottom cap stay valid (a COM-aimed push from below is straight up) and keep passing.

**Smoke (world level)**
1. A `WorldState` with one planted flag on flat ground and a `disc_launcher_s` round moving straight down, landing 1 m beside the pole.
2. Run `stepWorld` until the round explodes.
3. That tick, the flag is `k_flying` with vz > 0.
4. A few ticks later, its pole base is above the ground height it was planted at.

## Playtest steps

**PLAYTEST 802 (developer call D13), re-run**
1. Run `./play`, CTF map, local.
2. Drop your flag on open flat ground: carry it, throw it, let it plant.
3. Fire a small disc launcher at the floor about half a metre, then about one metre, beside the pole.
   - Correct: it pops up and away from the blast, clearly off the ground.
   - Wrong: it stays planted, or it only jitters.
   - Over-corrected: it rockets out of sight. Expect roughly as high as a disc-jumped light suit.
4. Repeat with an explosive hand grenade thrown at the pole base. It should pop out, but lower.
5. Repeat with a shock grenade. It should only just pop out at about 1 m.
6. Hose the pole base with a chaingun. It never moves.
7. Shoot a disc at the patch (above 2 m). It does not pop out.

**Numpad loadouts**
1. In play and alive, press Keypad 2.
   - Expected: "Loadout <name of row 2> selected" in amber below the top-centre time-scale row, visible for about 2 s and faded out by about 3 s. The body you are in is unchanged.
2. Press K and spawn: you spawn with row 2.
3. On the map screen and while watching (F8), Keypad 5 selects row 5 and its row lights up.
4. Check at both 1280×720 and 1920×1080 that the notice is centred and does not overlap the score box or the time-scale label. To test the overlap, change the time scale with Keypad + so the label shows.
5. With NumLock both on and off, Keypad 1–9 work.
6. With chat (Y) open, typing numpad digits does not select a loadout.
7. On a team whose suit rules forbid that row's suit: no notice, no change.

## Sequencing

Parts A and B share no files; they can go in either order or in parallel.

1. **B1.** `flag_hit_volume.hpp/.cpp`: declare and define `plantedFlagBlastVelocityDelta` and add its tests in `flag_hit_volume_test` (or wherever `flagBlastVelocityDelta` is tested). Green on its own.
2. **B2.** `flag_step.cpp`: switch `unearthPlantedFlags` to the new function and replace its header doc. Update `documentedPush` in `flag_step_test.cc`, add the new unearth tests and the world smoke, and update the `k_flag_com_height_mm` doc in `unbound/game/flag.hpp`. Run `tools/run_tests.sh`. Any other test that pinned "a floor blast beside a planted pole does not unearth" is now wrong by decision: flip it to the new behaviour and name it in the commit.
3. **A1.** `src/unbound/app/loadout_notice.hpp` with its BUILD `cc_library` and `cc_test`, plus `loadout_notice_test.cc`. Green on its own.
4. **A2.** Config: the nine `Binding` fields, their `BindingField` rows, the `configs/default.input.cfg` lines, the `keyPickerExtras` doc, and the `key_picker_test` / `game_config_test` additions. Green on its own; nothing reads the bindings yet.
5. **A3.** `main.cpp` wiring (scancode arrays, `resolveBinding`, `choose_loadout` returning `bool`, notice state, handler, `drawLoadoutNotice`) and the `:loadout_notice` dep on the binary. Run `bazel build //...`, `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check`.

A3 edits `main.cpp`. If PLAN-weapon-stow-and-equip (worktree present) or any other in-flight plan edits `main.cpp`, merge A3 after it. B1 and B2 conflict with no known in-flight plan; PLAN-reload-and-flag-reach touches only pose files.

## Open questions

(none: live re-equip, message placement and threshold handling were decided with the developer on 2026-09-29)

## Out of scope / follow-ups

- A refusal notice ("Loadout <name> is not allowed for your team") when `suitAllowedForTeam` rejects a pick. Today every refusal is silent.
- A HUD readout of the pending next-spawn loadout while alive.
- ISSUES "Flag-blast-push leftovers" (c) and (d) stay open.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: engineering values are marked; the blast and mass values come from the tables and are cited, not pinned.
- [x] No new dependency edge violates MAP.md. `app:loadout_notice` has no deps, and `flag_hit_volume.cpp` already includes `unbound/game/flag.hpp`.
- [x] Simulation invariants hold: `unearthPlantedFlags` stays pure, its output is still rounded to mm/s fixed-point state, and no time or wire change is made.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
