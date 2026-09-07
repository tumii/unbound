# PLAN-arm-alternatives: weapon-slot arm (railgun) and the grappling-hook dummy

Status: in progress (coder live, 2026-09-07)
Backlog source: docs/backlog/add-arm-alternatives.md
Concept sources: "csvs/unbound - weapons - public summary.csv" rows `arm slot weapons / general — usually the arm is used to toss grenades … but it can be exchanged for some other options … arm slot weapons are always aimed by the targeting laser`, `small weapon slot — grants additional small weapon slot`, `grappling hook — as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage`, `railgun — as many shots as grenade slots, shots special reeeealy fast projectile`; "csvs/unbound - numbers - weapons.csv" row `… replace throwing arm with a) railgun (nigh-hitscan, only 3/4/5 shots), b) grapling-hook (only attaches to some surfaces, only 1/2/2 shots)`; "csvs/unbound - loadout.csv" rows `arm-slot — … unique choices for replacing the arm are available (though this affects flagplay)`, `alternatives — we are considering an additional (medium) weaponslot or for instance a grappling hook (with only a few shots)`; "csvs/unbound - armors - public summary.csv" row `main arm — … hand actuator interchangable (arm-slot) … when used as weapon slot, is aimed with targeting laser`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The developer's draft, verbatim:

> Arm slot shall be customizable per load out:
> - utility arm (default, handles grenades , deployables and objectives (flag etc.))
> - additional weapon slot (capacity: small) -- throw button becomes slot button, weapon is drawn above right should -- mirror large weapon slot; special weapon that can ONLY be equipped here: railgun (cyan, cylinder as mock); ultra fast projectile leaves trail that is visible until next shot could be fired (1.5s with active reload); rail gun has number of shots like grenade (3/4/5); a shot takes 30s to regenerate
> - grappling hook. For this plan only a dummy that shoots a visible bright pink line that connects the arm to the attachment point (structures, players,... Not ground), but it despawns after 1s and has no physics effect (will come in follow up) reload characteristics are as railgun.

Resolved with the developer (2026-09-07), binding for this plan:

1. **Railgun hit ≈ 250 hp** (finisher tier: four hits per full light). Realised as a 5000 m/s slug of 0.1 kg (kinetic ≈ 72 hp) plus `flat_hit_damage` 180; no splash.
2. **Grapple cast** attaches to map structures, deployables and agent capsules; terrain and region walls are "ground" and ignored. A miss still draws the line to its full 40 m range for 1 s and consumes the shot.
3. Where the draft and the CSV differ, the draft wins: the grapple carries 3/4/5 shots at 30 s regeneration ("as railgun"), not the CSV's 1/2/2.

## Goal

The arm slot becomes a real per-loadout choice: the utility arm as today (grenades, deployables — later the flag), or a sixth *weapon* slot above the right shoulder whose exclusive weapon is a near-hitscan railgun with pouch-style ammo, or a grappling hook whose firing/cord visuals land now so the movement physics can follow in its own plan. This is the loadout CSV's "all movement enhancing options … are bound to this single slot" and TARGET.md's "more weapons" horizon, delivered through the arm-slot data (`ArmItem`, `Loadout::arm_item`, the pouch) that PLAN-deployables just landed.

## Scope

- In:
  - `ArmItem` gains `k_weapon` and `k_grapple`; `InventorySlot::k_arm` is a sixth inventory slot (capacity small, exists on every suit, occupied iff `arm_item == k_weapon`); `WeaponType::k_railgun` (`arm_only`: fits the arm slot and nothing else; any sidearm/small weapon fits the arm slot too).
  - F (`bind_throw`) and `bind_weapon_slot_arm` *select* the arm slot when the arm is a weapon slot; fire fires it. With the utility arm F throws/places as today; with the grapple F fires the hook (on release, no spin-up).
  - Railgun: `ProjectileKind::k_rail_slug`, 5000 m/s, 100 ms lifetime, no gravity/drag, 1.5 s slot cooldown (passive reload halves it when holstered, as every slot), pouch ammo `grenades_ready` (3/4/5, one shot back per 30 s), cyan cylinder mock, 1.5 s trail window (the trail history retention grows to match).
  - Grapple dummy: on F release a 50 mm sphere-cast from the arm's hand along the aim (40 m) against solids + agents; `PlayerState::grapple_anchor` / `grapple_remaining_ns` (1 s) ride the wire; both renderers draw a bright pink line hand→anchor; 3/4/5 shots, 30 s regeneration, 1.5 s cooldown; the arm plays its throw/return animation on the shot.
  - Right-shoulder held mount (mirror of the large slot's shoulder mount); the arm-slot weapon idles in the back stack at lateral index 5.
  - Loadout validation/repair, config keys (`loadout_N_arm_item` tokens `weapon|grapple`, new `loadout_N_arm_weapon`), loadout screen (arm combo + arm-weapon combo), loadout stats, HUD arm row (weapon row for a normal arm weapon; pips + cooldown overlay for railgun/grapple), `SpawnRequestData` (6 weapon bytes), wire format 18 → 19.
  - Sound: a fire timbre for the slug (existing fire-event path). KEYS.md rows for F and `bind_weapon_slot_arm`.
- Out (non-goals and follow-ups):
  - Grapple physics (pull, cord cut by damage, attach to flags), the targeting laser, "direct-use" firing of the arm weapon without equipping it (ISSUES "Melee and grenade as equip *or* direct-use" stays open for the utility arm), the flag/ball arm items.
  - Railgun charge-up, scope/zoom, penetration; a railgun "sniper" damage tier (playtest first).
  - Numbered keys 1–4 selecting the arm slot (F only), the arm slot as the spawn default, bots using arm alternatives.
  - Region walls as grapple targets (follow-up in ISSUES if the movement plan wants them).

## Current state

- **Arm data** (STATUS "Deployables: ground mines and the protector turret", "The arm slot"): `physics/arm_item.hpp` `ArmItem{k_grenade, k_protector_turret}`, `k_arm_item_count = 2`, `armItemToken`/`armItemFromToken`; `physics/weapon.hpp` `projectileKindFor`, `armItemName`, `armCapacity(suit, item)`, `armReloadNs(item)`, `armPlaces(item, grenade)`, `weaponFitsSlot(t, suit, s)`; `physics/loadout.hpp` `InventorySlot{k_melee, k_sidearm, k_small, k_medium, k_large}`, `k_inventory_slot_count = 5`, `categoryOfSlot`, `suitHasSlot`, `Loadout{suit, weapons[5], grenade, arm_item}`, `validateLoadout`/`repairLoadout` (L99–160), `nthWeaponSlot` (loops `i = 1..4`), `defaultSpawnSlot`, `defaultLoadout` (brace-initialised `weapons` at L233–245); brace-initialised loadouts also in `physics/tutorial_course.hpp` L208–229, L292.
- **Step** (`physics/physics_world.cpp`): slot switch L1306–1320 (`desired_slot < k_inventory_slot_count && weapons[desired] != k_none`), melee lock, passive reload L1350–1357, fire decision L1367–1376 (`weaponSpec(...).automatic`, cooldown), pouch refill L1379–1397 (`armCapacity`/`armReloadNs`), `stepArm` call L1405–1408 (`k_arm_spinup_ns`, `weaponSpec(k_arm_throw).fire_cooldown`), `stepArm` itself L437–455 (launch = `charge >= spinup && !held && !release_locked`). `world_step.cpp` L184–230 the throw/place branch on `throw_requested_this_tick`; `spawnFiredProjectile` (projectile.cpp) takes the muzzle from `muzzlePoint` → `heldWeaponPose`.
- **Poses** (`physics/weapon_shape.hpp`, `weapon_pose.hpp`): `WeaponMount{k_hand, k_shoulder, k_left_side, k_right_side, k_back}`, `heldMount(category)`/`idleMount(category)`, `weaponPose(state, aim, slot, mount)` (shoulder = `eye + f·(forward·700 − right·350 + up·200)`; back = lateral `(slot_index − 3)·100 mm`), `heldWeaponPose`, `idleWeaponPose`, `weaponBoxPoses` (array by `k_inventory_slot_count`), `weaponBoxHalfExtents`, `weaponParts` (empty ⇒ one box), `arm_pose.hpp` `armMotion` (reads `weaponSpec(k_arm_throw).fire_cooldown`), `armPose(...).hand`.
- **Projectiles**: `physics/projectile_kind.hpp` (5 kinds, `k_projectile_kind_count` = `k_projectile_hue_count` static_assert), `projectile_properties.hpp` tables, `projectile.hpp` `isSmall` (chaingun only), `k_damage_per_joule = 5.76e-5` (projectile.cpp L58), `resolveProjectileCollisions` swept agent/pair tests, terrain crossing bisection (handles the chaingun's 8.3 m/tick; a 50 m/tick slug uses the same swept tests). `world/projectile_palette.hpp` 5 hues; `audio/sound.cpp` `fireTone` switch; `render/visuals.hpp` `trailWindowNsForProjectile`, `k_trail_history_retention_ns = 500 ms`; `renderer3d_impl.cpp` `updateTrails`/`seedTrail`, `renderer.cpp` L975+ trail drawing.
- **Input**: `input/keymap.hpp` `InputAction::k_weapon_slot_arm` (no-op today, ISSUES "Housekeep-config-files follow-ups (b)"), `EgoContext{weapons, current_slot, ...}` filled by `app/ego_context.cpp`; `keymap.cpp` L95–140 (`throw_held = at(k_throw)`, numbered keys via `nthWeaponSlot`, melee/next/prev/last).
- **HUD** (`render/hud.cpp`): `weaponsRowCount` L387, `drawWeaponsElement` occupied-slot loop L408–416, `draw_row`, `draw_grenade_row` L473–530 (pips from `grenadePipFills`, cooking overlay), `hud_bar_values.cpp` `armFillFraction`; `app/hud_weapon_keys.cpp` L28 `labels.arm = keyLabelWithFallback(bind_throw, bind_weapon_slot_arm)`.
- **Config / screen / stats / spawn**: `config/game_config_fields.cpp` nine keys per loadout; `app/loadout_config.{hpp,cpp}` `installLoadoutChoices` (`k_weapon_slot_suffixes`), `loadoutFromConfig`/`loadoutToConfig`; `app/loadout_screen.cpp` `k_weapon_slots` (4), `weaponOptionsForSlot`, the arm combo (L32–60), grenade line L231–239; `app/loadout_stats.cpp` L55–75; `app/session.cpp` `makeSpawnState…` (sets `weapons`, `arm_item`, `grenades_ready`); `net/messages.cpp` `decodeSpawnRequest` (weapons = `k_inventory_slot_count` bytes); `sync/serialization.cpp` `k_snapshot_format_version = 18`, `putPlayer`/`getPlayer` (L330–400; `checkedInventorySlot` uses the count).
- **Render effects**: `render/entity_effects.hpp` `addWeaponBoxes`, `addArm`; `render/entity_renderer.hpp` `addOrientedCylinder`; `renderer.cpp` `drawWeaponBoxes`, `drawArm` (L907, L946), `SDL_RenderLine` usage.
- **ISSUES.md touched**: "Weapons-balance follow-ups (d) the arm as an equippable slot (`bind_weapon_slot_arm` no-op)" and "Housekeep-config-files follow-ups (b)" close for the weapon-arm; "Melee and grenade as equip *or* direct-use" stays (utility arm). PLAYTEST §BA 's arm findings are unaffected.

## Design

### Data (`physics:types` leaves)

`physics/loadout.hpp`: `InventorySlot::k_arm` appended (index 5), `k_inventory_slot_count = 6`; `categoryOfSlot(k_arm) = SlotCategory::k_small` (draft: "capacity: small"); `suitHasSlot(suit, k_arm) = true` for every suit (the slot is the arm; whether it holds a weapon is the loadout's `arm_item`). `nthWeaponSlot` and `defaultSpawnSlot` loop `i = 1 .. k_arm − 1` (the arm slot is neither numbered nor the spawn default). Every brace-initialised `weapons` (loadout.hpp L233–245, tutorial_course.hpp L208–229 and L292, `app/session.cpp` boss loadout, tests) gets an explicit sixth `WeaponType::k_none` — a missing element value-initialises to `k_melee` (enum 0), which `validateLoadout` rejects.

`physics/weapon_table.hpp`: `WeaponType::k_railgun` inserted before `k_arm_throw` (wire indices of `k_arm_throw`/`k_none` shift; dev formats are unversioned), `k_weapon_type_count = 18`; `WeaponSpec` gains `bool arm_only = false` (last member; every existing row unchanged); row `{k_railgun, "Railgun", SlotCategory::k_small, ProjectileKind::k_rail_slug, 1'500'000'000 * ns, 5'000'000.0, false, 100, 1, 180.0, true}` — cooldown 1.5 s (draft "1.5s with active reload"), speed 5000 m/s (draft "ultra fast": 50 m per tick, 500 m in its 100 ms lifetime), `flat_hit_damage` 180 (decision 1: 0.5·0.1 kg·(5000 m/s)²·5.76e-5 ≈ 72 + 180 ≈ 252). `weaponConfigToken(k_railgun) = "railgun"`.

`physics/projectile_kind.hpp`: `ProjectileKind::k_rail_slug` (index 5), count 6; `world/projectile_palette.hpp` hue 5 = `{0.2f, 0.95f, 1.0f}` (draft: cyan), `k_projectile_hue_count = 6`. `projectile_properties.hpp`: physics `{40.0 * mm, 0.1 * kg, 0.0, 0.0 / mm, false}` (engineering: a 40 mm slug, no gravity, no drag — "nigh-hitscan"), yield `{100'000'000 * ns, false, false, 0, 0, 0}`. `projectile.hpp` `isSmall` returns true for `k_rail_slug` too (a bullet: passes through other bullets, detonates explosives per PLAN-deployables' pair rule, deflects balls).

`physics/arm_item.hpp`: `ArmItem::k_weapon` (2, token `"weapon"`), `k_grapple` (3, token `"grapple"`), `k_arm_item_count = 4`. Doc: `k_weapon` — the arm is `InventorySlot::k_arm`, a small-capacity weapon slot; `k_grapple` — the grappling hook.

`physics/constants.hpp`: `k_railgun_reload_ns = 30'000'000'000 * ns` (draft), `k_grapple_reload_ns = 30'000'000'000 * ns` (draft "as railgun"), `k_grapple_fire_cooldown_ns = 1'500'000'000 * ns` (draft), `k_grapple_range_mm = 40'000.0 * mm` (engineering choice), `k_grapple_hook_radius_mm = 50.0 * mm` (engineering: the cast's sphere), `k_grapple_line_ns = 1'000'000'000 * ns` (draft "despawns after 1s").

`physics/weapon.hpp`:
- `armCapacity`: `k_weapon` and `k_grapple` → `grenadeCountForSuit(suit)` (draft 3/4/5).
- `armReloadNs`: `k_weapon` → `k_railgun_reload_ns`, `k_grapple` → `k_grapple_reload_ns`.
- new `armSpinupNs(item)`: grenade/protector → `k_arm_spinup_ns`; grapple → 0; weapon → 0 (unused).
- new `armFireCooldownNs(item)`: grenade/protector → `weaponSpec(k_arm_throw).fire_cooldown`; grapple → `k_grapple_fire_cooldown_ns`; weapon → 0 (unused: the arm weapon reloads through `slot_cooldown_remaining[k_arm]`).
- new `armUsesThrowKey(item)`: false for `k_weapon` (F selects the slot), true otherwise.
- `armItemName`: "Arm weapon" / "Grapple". `projectileKindFor`: `k_grenade` for the new items (never read; `armPlaces` false, `stepWorld` branches on `arm_item` first — documented).
- `weaponFitsSlot(t, suit, s)`: `s == k_arm` ⇒ `t == k_none || t == k_railgun || (weaponSpec(t).slot is k_sidearm or k_small)`; any other `s` ⇒ `!weaponSpec(t).arm_only && today's rule`.
- `validateLoadout` additions: `arm_item == k_weapon` ⇒ `weapons[k_arm] != k_none && weaponFitsSlot(weapons[k_arm], suit, k_arm)`; any other `arm_item` ⇒ `weapons[k_arm] == k_none`. `repairLoadout`: an ill-fitting arm weapon becomes `k_none`; `k_weapon` with an empty arm slot becomes `k_railgun`; a non-`k_weapon` item clears the arm slot.

`physics/state.hpp` `PlayerState`: `Vec3Point<ExactLength> grapple_anchor;` `NanosecondI64 grapple_remaining_ns = 0 * ns;` (both authoritative, ride the wire; the line is drawn while `> 0`), transient `bool grapple_requested_this_tick = false;` (same spirit as `throw_requested_this_tick`, never serialised).

`physics/weapon_shape.hpp`: `WeaponMount::k_right_shoulder`; `weaponBoxHalfExtents(k_railgun) = {40, 40, 300} mm`; `weaponParts(k_railgun)` = one `k_cylinder` part `{offset 0, half_extents {40, 40, 300}}` (draft "cylinder as mock"); `heldMountForSlot(InventorySlot slot, SlotCategory category)`: `k_arm` → `k_right_shoulder`, else `heldMount(category)`; `idleMountForSlot(slot, category)`: `k_arm` → `k_back`, else `idleMount(category)`.

### Sim

- **Slot switch / fire** (`step()`): unchanged rule, now `desired_slot` may be `k_arm`. Fire gate addition: when `new_current_weapon == k_railgun`, `fire_requested` additionally needs `prev.grenades_ready > 0` (the pouch is the ammo) and a fire decrements `new_grenades_ready` (the refill block already runs on `armCapacity(suit, arm_item)` / `armReloadNs(arm_item)`, i.e. 3/4/5 and 30 s for `k_weapon`). The 1.5 s `slot_cooldown_remaining[k_arm]` behaves like any slot (halved recovery when not equipped = passive reload).
- **Arm** (`step()`): `arm_held = input.throw_held && armUsesThrowKey(prev.arm_item)`; `stepArm(..., arm_held, melee_locks, prev.grenades_ready, armSpinupNs(prev.arm_item), armFireCooldownNs(prev.arm_item), dt)`. A launch with `arm_item == k_grapple` sets `grapple_requested_this_tick` (not `throw_requested_this_tick`) and decrements the pouch as today. With spin-up 0 the hook fires on the tick F is released (`stepArm`'s launch needs `!held`; a held key keeps the charge counting — documented). `grapple_remaining_ns` decays by `dt` to 0 every tick; `grapple_anchor` carries forward.
- **Grapple cast** (`world_step.cpp`, after the agents step, beside the throw loop): for each agent with `grapple_requested_this_tick`: `origin = armPose(agent, aim_dir).hand` (as `Vec3Point<ExactLength>`), `aim_dir = normalize(input.aim_target − origin)`, falling back to `aimDirFromYawPitch(view_yaw, view_pitch)` when `|aim_target − origin| < 1 mm`; `anchor = grappleCast(origin, aim_dir, k_grapple_range_mm, solids, next.agents, agent.agent_id)`; write `grapple_anchor = anchor`, `grapple_remaining_ns = k_grapple_line_ns`. No event, no projectile, no force.
- **Railgun spawn**: `spawnFiredProjectile` is unchanged; `muzzlePoint` → `heldWeaponPose` → `heldMountForSlot(k_arm, …)` = right shoulder, so the slug leaves from above the right shoulder.
- `physics/grapple.{hpp,cpp}` (`:sim`): `grappleCast` (API below) — a sphere of `k_grapple_hook_radius_mm` swept `origin → origin + dir·range`: against every agent except `self` via `sweptSphereCapsuleOverlap` (capsule axis endpoints from `collisionVolumeForSuitType`, current positions), against `solids` via `sweptStructureContacts(solids, p0, p0, p1, p1, radius, &hit_t)`; the smallest `hit_t` wins; result `origin + dir·range·hit_t` rounded to int mm; no hit ⇒ the range end (decision 2).

### Input (`input/keymap`, `app/ego_context`)

`EgoContext` gains `ArmItem arm_item = ArmItem::k_grenade;` (filled from `view.state.arm_item`). `KeyMapper::map`: `bool const arm_is_weapon = ego.arm_item == ArmItem::k_weapon && ego.weapons[k_arm] != k_none;` — `throw_held = at(k_throw) && !arm_is_weapon`; a rising edge of `k_throw` **or** `k_weapon_slot_arm` with `arm_is_weapon` sets `desired_slot = k_arm`, `weapon_event = true`; `k_weapon_slot_arm` stays a no-op otherwise. `nextOccupiedSlot` already wraps over every occupied index, so next/prev/last reach the arm slot.

### Render

- `weapon_pose.hpp` `weaponPose`: `k_right_shoulder` = the shoulder formula with `+ basis.right * k_shoulder_muzzle_left_mm` (mirror). `heldWeaponPose`, `idleWeaponPose`, `weaponBoxPoses` use `heldMountForSlot`/`idleMountForSlot`. The back stack's lateral index 5 puts the idle arm weapon at `+200 mm` right — the mirror of the small slot's `−100`.
- `arm_pose.hpp` `armMotion`: `reload = armFireCooldownNs(state.arm_item)` (the grapple's 1.5 s cycle; grenades unchanged). For `k_weapon` the arm is drawn idle (its actuator is the weapon; CSV "hand actuator interchangeable").
- Grapple line: `render/visuals.hpp` `k_grapple_line_color = SDL_FColor{1.0f, 0.2f, 0.8f, 1.0f}` (draft "bright pink"), `k_grapple_line_radius_mm = 20.0` (engineering). 3D: `entity_effects::addGrappleLine(entity_renderer, state, aim_dir)` — while `grapple_remaining_ns > 0`, one `addOrientedCylinder(midpoint, dir, radius, half_length, k_grapple_line_color)` from `armPose(state, aim_dir).hand` to `grapple_anchor`; called where `addArm` is. 2D: `drawGrappleLine` — `SDL_RenderLine` between the two points projected with `sliceCoordinate`/`worldToScreen`, same gate; called after `drawArm`.
- Slug: drawn by the existing non-disc path (a sphere of the physics radius) plus the tracer streak; `trailWindowNsForProjectile(k_rail_slug) = 1'500'000'000` (draft: "visible until next shot could be fired (1.5s)"), `k_trail_history_retention_ns = 1'500'000'000` (its own comment requires ≥ the longest window). Both renderers' trail draw already runs per kind window.
- Sound: `fireTone(k_rail_slug) = {1600.0, 120, 0.32, 2, 0.05, 0.10}` (engineering: a sharp high crack with a short tail).

### HUD (`render/hud.cpp`, `hud_bar_values`)

- `weaponsRowCount`/`drawWeaponsElement`: the occupied-slot loops skip `k_arm` (it is the arm row).
- The arm row (`draw_grenade_row`, renamed `draw_arm_row`) by `arm_item`:
  - `k_grenade` / `k_protector_turret`: unchanged.
  - `k_weapon` with `weapons[k_arm] == k_railgun`: name "Railgun", `armCapacity` pips filled by `grenadePipFills`, the overlay = `1 − slot_cooldown_remaining[k_arm] / weaponSpec(k_railgun).fire_cooldown` (the "cooking" overlay reused as the reload), active outline when `current_slot == k_arm`, key cap `weapon_keys.arm`.
  - `k_weapon` with any other weapon: today's `draw_row(name, is_active, reload_fraction, colour, weapon_keys.arm)`.
  - `k_grapple`: name "Grapple", pips, overlay = `1 − arm_cooldown_remaining / armFireCooldownNs(k_grapple)`.
- `armFillFraction`: spin-up from `armSpinupNs(snap.arm_item)` (0 ⇒ treat as full).

### Config, loadout screen, stats, spawn, wire

- `config/game_config.hpp`: `loadout_N_arm_weapon = "none"` (N = 1..9); `game_config_fields.cpp`: ten keys per loadout, `_arm_weapon` an `EnumField` with runtime choices; `_arm_item` choices `grenade|protector|weapon|grapple`; `configs/default.loadouts.cfg` gains the nine lines.
- `app/loadout_config`: `installLoadoutChoices` fills `_arm_weapon` with `none` + every row where `weaponFitsSlot(row, suit?, k_arm)` — the slot has no suit dependency, so use `weaponFitsSlot(row.type, SuitType::k_light, k_arm)`; `loadoutFromConfig`/`loadoutToConfig` map `weapons[k_arm]` ↔ `arm_weapon`.
- `app/loadout_screen.cpp`: arm combo entries Grenade / Protector (heavy) / Weapon / Grapple; when Weapon, a weapon combo (`weaponOptionsForSlot(suit, k_arm)`) follows on the same line; chassis/payload combos `BeginDisabled` unless Grenade.
- `app/loadout_stats.cpp`: `grenade_line` = `"<n> shots · Railgun"` for `k_weapon`+railgun, `"Arm: <weapon name>"` for another arm weapon, `"<n> x Grapple"` for `k_grapple`; `weapon_names`/`dps_estimate` cover index 5 automatically (railgun dps = 1/1.5 s).
- `app/session.cpp` spawn builder: unchanged code (`weapons` copies six entries; `grenades_ready = armCapacity`); `grapple_*` default.
- Wire: `k_snapshot_format_version` 18 → 19; `putPlayer`/`getPlayer` append `grapple_anchor` (point) and `grapple_remaining_ns` (`< 0` ⇒ `"deserialize: bad grapple_remaining_ns"`) right after `throw_requested_this_tick`; `weapons` and `slot_cooldown_remaining` grow to six through the constant; `checkedInventorySlot` accepts 5; `SpawnRequestData` carries six weapon bytes (`decodeSpawnRequest`'s comment/`header_bytes` derive from `k_inventory_slot_count`); `checkedWeapon` range 18; `checkedArmItem` range 4; `ProjectileKind` range 6.
- KEYS.md: F row → "Throw / place (utility arm) · select the arm weapon slot (weapon arm) · fire the grapple on release"; `bind_weapon_slot_arm` row → "Equip the arm weapon slot (weapon arm only; no-op otherwise)".

### Threads / net / dependencies

All behaviour is in `stepWorld`/`step()`; the app supplies `arm_item` to the keymap and draws from state. Grapple visuals ride `PlayerState` (joined clients see the line from snapshots; no event). Railgun rounds are ordinary projectiles (fire events, reconstruction, sound as any kind). No new package edge: `physics:sim` → `physics:types`/`world` exist; `render` → `physics` exists. `scripts/dependency-graph.sh --check` must stay green.

### Public API sketch

```cpp
// src/unbound/physics/loadout.hpp
/// \brief ... `k_arm`: the utility arm as a small-capacity weapon slot (PLAN-arm-alternatives);
///   occupied iff `Loadout::arm_item == ArmItem::k_weapon`; never selected by the numbered keys
///   nor `defaultSpawnSlot`.
enum class InventorySlot : std::uint8_t { k_melee, k_sidearm, k_small, k_medium, k_large, k_arm };
inline constexpr std::size_t k_inventory_slot_count = 6;
/// categoryOfSlot \detail addition: `k_arm` -> `SlotCategory::k_small`.
/// suitHasSlot \detail addition: `k_arm` is true for every suit.
/// validateLoadout \detail addition: `arm_item == k_weapon` requires `weapons[k_arm] != k_none`
///   and `weaponFitsSlot(weapons[k_arm], suit, k_arm)`; every other arm_item requires
///   `weapons[k_arm] == k_none`. repairLoadout: an ill-fitting arm weapon -> k_none; k_weapon with
///   an empty arm slot -> k_railgun; a non-k_weapon item clears the arm slot.
/// nthWeaponSlot / defaultSpawnSlot \detail addition: the arm slot is never counted/returned.

// src/unbound/physics/weapon_table.hpp
/// \brief ... `arm_only`: the row fits only `InventorySlot::k_arm` (the railgun).
struct WeaponSpec { /* existing */ bool arm_only = false; };
/// k_railgun row: "Railgun", SlotCategory::k_small, k_rail_slug, 1.5 s, 5'000'000 mm/s,
///   semi-auto, damage_percent 100, 1 pellet, flat_hit_damage 180, arm_only.

// src/unbound/physics/weapon.hpp
/// \brief Spin-up before the arm launches `item`: k_arm_spinup_ns for a grenade/protector, 0 for
///   the grapple (fires on release) and for k_weapon (never spun up).
[[nodiscard]] constexpr NanosecondI64 armSpinupNs(ArmItem item);
/// \brief The arm's own reload after launching `item`: weaponSpec(k_arm_throw).fire_cooldown for
///   a grenade/protector, k_grapple_fire_cooldown_ns (1.5 s) for the grapple, 0 for k_weapon
///   (the arm weapon reloads through slot_cooldown_remaining[k_arm]).
[[nodiscard]] constexpr NanosecondI64 armFireCooldownNs(ArmItem item);
/// \brief False for k_weapon (F selects the slot instead of driving stepArm), true otherwise.
[[nodiscard]] constexpr bool armUsesThrowKey(ArmItem item);
/// weaponFitsSlot \detail addition: `s == k_arm` accepts k_none, k_railgun and every row whose
///   category is k_sidearm or k_small; every other slot rejects an `arm_only` row.
/// armCapacity: k_weapon / k_grapple -> grenadeCountForSuit(suit).
/// armReloadNs: k_weapon -> k_railgun_reload_ns (30 s); k_grapple -> k_grapple_reload_ns (30 s).

// src/unbound/physics/weapon_shape.hpp
enum class WeaponMount : std::uint8_t { k_hand, k_shoulder, k_left_side, k_right_side, k_back,
                                        k_right_shoulder };
/// \brief `heldMount(category)`, except `slot == k_arm` -> k_right_shoulder (draft: "drawn above
///   right shoulder -- mirror large weapon slot").
[[nodiscard]] constexpr WeaponMount heldMountForSlot(InventorySlot slot, SlotCategory category);
/// \brief `idleMount(category)`, except `slot == k_arm` -> k_back (lateral index 5).
[[nodiscard]] constexpr WeaponMount idleMountForSlot(InventorySlot slot, SlotCategory category);
/// weaponPose \detail addition: k_right_shoulder = the k_shoulder formula mirrored: muzzle =
///   eye + f * (forward * k_shoulder_muzzle_forward_mm + right * k_shoulder_muzzle_left_mm +
///   up * k_shoulder_muzzle_up_mm).

// src/unbound/physics/state.hpp (PlayerState)
/// The last grapple cast's attachment point (or its range end on a miss); meaningful while
///   `grapple_remaining_ns > 0`. Authoritative, rides the wire.
Vec3Point<ExactLength> grapple_anchor;
/// Time the grapple line stays drawn: set to k_grapple_line_ns by stepWorld on a cast, decays by
///   dt each tick in step(). Authoritative, rides the wire.
NanosecondI64 grapple_remaining_ns = 0 * ns;
/// Transient (never serialised): this tick's step() launched the grapple (arm_item == k_grapple).
bool grapple_requested_this_tick = false;

// src/unbound/physics/grapple.hpp  (:sim)
/// \brief The point the grappling hook attaches to: a sphere of `k_grapple_hook_radius_mm` swept
///   from `origin` along unit `dir` for `range_mm` against `solids` (map structures + deployables,
///   sweptStructureContacts) and every agent's capsule except `self` (sweptSphereCapsuleOverlap,
///   current positions); the nearest hit's point `origin + dir * range * hit_t`, else the range
///   end. Terrain and regions are never hit (decision 2). Rounded to int mm. Pure.
/// \pre `dir` is a unit vector; `range_mm > 0`.
[[nodiscard]] Vec3Point<ExactLength> grappleCast(Vec3Point<ExactLength> const& origin,
                                                 Vec3<double> const& dir, MilliMeterF64 range_mm,
                                                 std::span<StructurePrimitive const> solids,
                                                 std::vector<PlayerState> const& agents,
                                                 std::uint64_t self);

// src/unbound/physics/physics_world.hpp  (doc deltas on step())
/// \detail additions: a railgun fire (currentWeapon == k_railgun) also needs grenades_ready > 0
///   and decrements it; the arm runs stepArm with `throw_held && armUsesThrowKey(arm_item)`,
///   armSpinupNs(arm_item), armFireCooldownNs(arm_item); a grapple launch sets
///   grapple_requested_this_tick instead of throw_requested_this_tick; grapple_remaining_ns
///   decays by dt.

// src/unbound/input/keymap.hpp
struct EgoContext { /* existing */ ArmItem arm_item = ArmItem::k_grenade; };
/// map \detail addition: with `ego.arm_item == k_weapon && ego.weapons[k_arm] != k_none`, a
///   rising edge of k_throw or k_weapon_slot_arm sets desired_slot = k_arm (a weapon event) and
///   throw_held is always false; otherwise throw_held = levels[k_throw] and k_weapon_slot_arm is
///   a no-op, as before.

// src/unbound/render/entity_effects.hpp / renderer.cpp
/// \brief The grapple cord while `state.grapple_remaining_ns > 0`: one k_grapple_line_radius_mm
///   cylinder from armPose(state, aim_dir).hand to state.grapple_anchor in k_grapple_line_color.
/// \pre `aim_dir` is a unit vector.
void addGrappleLine(EntityRenderer&, PlayerState const& state, Vec3<double> const& aim_dir);
```

## Acceptance criteria

- `InventorySlot::k_arm`, `k_inventory_slot_count == 6`; every brace-initialised loadout carries an explicit sixth entry; `bazel test //...` green.
- `WeaponType::k_railgun` (`arm_only`, token `railgun`), `ProjectileKind::k_rail_slug` (cyan hue, 5000 m/s, 100 ms, `isSmall`), `ArmItem::k_weapon`/`k_grapple` (tokens), constants and `weapon.hpp` helpers as specified.
- `validateLoadout`/`repairLoadout` rules as specified; the railgun is rejected in every non-arm slot; a chaingun M is rejected in the arm slot; a pistol is accepted there.
- With `arm_item = weapon` + railgun: F or `bind_weapon_slot_arm` equips slot 5, fire launches a slug from the right-shoulder muzzle with a 1.5 s slot cooldown, consumes one pouch shot, refills one per 30 s; with 0 shots fire does nothing; a direct hit on a light removes ≈ 250 hp (shield first).
- The slug's trail is drawn for 1.5 s after the shot in both backends; the railgun box is a cyan cylinder above the right shoulder when equipped, in the back stack (index 5) otherwise.
- With `arm_item = grapple`: F release casts; `grapple_anchor` is the nearest structure/deployable/agent hit within 40 m else the range end; `grapple_remaining_ns` starts at 1 s and decays; both backends draw the pink line hand→anchor while it is positive; the pouch/refill/cooldown are 3/4/5, 30 s, 1.5 s; the arm plays throw+return.
- With the utility arm nothing changes (throw/place as before; `bind_weapon_slot_arm` no-op).
- HUD arm row per item as specified; occupied-slot rows never list the arm slot.
- Config keys round-trip; loadout screen shows the arm combo and the arm-weapon combo; stats line as specified; `SpawnRequestData` round-trips six weapons and the new items; wire version 19; every new range check throws on a forged byte.
- KEYS.md rows updated; `scripts/dependency-graph.sh --check` passes.

## Test contract

Do not test: tuning numbers (speed, damage split, radii, colours, trail window), ImGui layout, the exact overlay fractions' pixel output.

- `categoryOfSlot(k_arm) == k_small`; `suitHasSlot(suit, k_arm)` true for all three suits.
- `weaponFitsSlot`: (railgun, k_arm) true; (railgun, k_small/k_medium/k_large/k_sidearm) false; (pistol, k_arm) true; (chaingun_s, k_arm) true; (chaingun_m, k_arm) false; (k_none, k_arm) true; (melee, k_arm) false.
- `validateLoadout`/`repairLoadout`: {weapon, railgun} valid on every suit; {weapon, k_none} invalid → repaired to railgun; {grenade, railgun in arm} invalid → arm slot cleared; {weapon, mortar in arm} invalid → k_none then (still invalid) → railgun; raw arm_item byte 4 invalid → grenade.
- `nthWeaponSlot`: a loadout with four hand weapons and a railgun: `n = 5` → nullopt, `n = 4` → k_large. `defaultSpawnSlot` never returns 5.
- `armSpinupNs`/`armFireCooldownNs`/`armUsesThrowKey`/`armCapacity`/`armReloadNs`: the table above, all four items.
- `heldMountForSlot`/`idleMountForSlot`: k_arm → right shoulder / back; other slots equal `heldMount`/`idleMount`.
- `weaponPose` at `k_right_shoulder`: `center + forward·half_z` equals the shoulder muzzle with the lateral sign flipped (mirror about the aim plane), for each suit and a level and a vertical aim.
- `weaponBoxHalfExtents(k_railgun)` positive; `weaponParts(k_railgun)` one cylinder within the envelope; `weaponPartPoses` places it at the envelope centre.
- `step()`: (a) `arm_item = weapon`, railgun, `desired_slot = 5` → `current_slot == 5`, slot_switch_ticks reset; (b) fire with 3 shots → `fire_requested_this_tick`, `fired_weapon == k_railgun`, `grenades_ready == 2`, `slot_cooldown_remaining[5] == 1.5 s`; (c) fire with 0 shots → no fire; (d) `throw_held` with `arm_item = weapon` → `arm_charge_ns` stays 0; (e) `arm_item = grapple`, `throw_held` one tick then released → `grapple_requested_this_tick` on the release tick, pouch decremented, `arm_cooldown_remaining == 1.5 s`; held for 50 ticks → no launch until release; (f) `grapple_remaining_ns` decays to 0 and never below; (g) refill: `arm_item = weapon` at 2/3 shots → back to 3 after 30 s; grapple likewise.
- `grappleCast`: flat fixture: (a) a box 10 m ahead → anchor on its near face (within one sweep substep of `x = box_min − radius`); (b) an agent 5 m ahead and the box behind → the agent's capsule surface; (c) `self` excluded — the caster's own capsule at the origin never hits; (d) nothing → `origin + dir·range`; (e) terrain below the ray (aim down at open ground) → range end (not the ground); (f) a deployable in `solids` is hit like a structure.
- `stepWorld`: an agent with grapple and `throw_held` pressed then released → `grapple_anchor` set and `grapple_remaining_ns == 1 s` on the release tick; a railgun fire → one `FireEvent` with `k_rail_slug` at the right-shoulder muzzle and `|velocity| == 5'000'000 mm/s`; a slug through a light 20 m away → `DamageEvent` amount in [240, 265]; `replay_test` fixture with a railgun and a grapple agent stays deterministic.
- `KeyMapper`: arm weapon present: k_throw rising edge → `desired_slot == 5`, `throw_held == false`; k_weapon_slot_arm rising edge → same; grenade arm: k_throw → `throw_held == true`, `desired_slot` unchanged; k_weapon_slot_arm → nothing.
- Serialization: round-trip a PlayerState with `current_slot = 5`, six weapons incl. railgun, `grapple_anchor`, `grapple_remaining_ns = 123`; negative `grapple_remaining_ns` throws; weapon byte 18 throws; arm item byte 4 throws; projectile kind byte 6 throws; version 19 pinned. `SpawnRequestData` round-trip with six weapons.
- Config: `loadout_1_arm_weapon = railgun`, `loadout_1_arm_item = weapon` round-trip; `arm_weapon = mortar` is repaired.
- HUD: `weaponsRowCount` with a railgun loadout = occupied hand slots + 1 (the arm row); `grenadePipFills` for `k_weapon` at 1/3 shots and 15 s into the refill → `fills = {1, 0.5, 0, 0, 0}`.
- `installLoadoutChoices`: `_arm_weapon` choices contain `railgun`, `pistol`, `chaingun_s` and not `chaingun_m`/`mortar`.
- Smoke: host + client session (`net_session_test` style): the client spawns with {weapon, railgun}, equips via desired_slot 5, fires; the host's world shows a `k_rail_slug` and the client receives the fire event; a grapple client's anchor appears in the host snapshot.

## Playtest steps

1. Loadout: light, arm = Weapon, arm weapon = Railgun. Spawn on `testbed`: a cyan cylinder sits in the back stack right of the large slot. Press F: it swings up above the **right** shoulder (mirror of a mortar's top-left), the HUD arm row highlights "Railgun" with 3 pips. Correct: swap animation, key cap shows F.
2. Fire at a wall 100 m away: an instant cyan streak from the right shoulder to the wall, fading over ~1.5 s; the row's overlay refills over 1.5 s; one pip empties and refills over 30 s. Wrong: a visible slow ball; a trail that vanishes in 0.5 s; the streak starting at the left shoulder.
3. Hit a bot light twice: it should die on the fourth hit (≈250 each) — count hits. Over-tuned if two kill it.
4. Fire three shots quickly (1.5 s apart): the fourth press does nothing until a pip returns.
5. Put a pistol in the arm slot instead: F equips it above the right shoulder; the row shows a normal reload bar; unlimited ammo.
6. Loadout: arm = Grapple. Aim at a structure 20 m away, tap F: a bright pink line from the arm's hand to the structure face for 1 s, the arm throws and returns. Aim at a bot: the line ends on its body. Aim at open ground: the line runs 40 m into the air and ends there. Three shots, then 30 s per shot.
7. Utility arm loadouts: throwing, placing and `bind_weapon_slot_arm` (bind it to a key first) behave exactly as before.
8. Join a hosted session: the host's railgun streaks, right-shoulder box and pink grapple lines are visible on the client.
9. 2D slice view: the railgun box and the grapple line show as a cylinder cross-section / a line where the slice crosses them.

## Sequencing

Every step leaves the tree green.

1. `physics:types`: `InventorySlot::k_arm` + count, `categoryOfSlot`/`suitHasSlot`, brace-init fixes (loadout.hpp, tutorial_course.hpp, session.cpp, tests), `nthWeaponSlot`/`defaultSpawnSlot` bounds; `WeaponType::k_railgun` + `arm_only` + row + token; `ProjectileKind::k_rail_slug` + palette + property rows + `isSmall`; `ArmItem` values + tokens; constants; `weapon.hpp` helpers + `weaponFitsSlot`; `validateLoadout`/`repairLoadout`; `PlayerState` fields; `weapon_shape.hpp` mount/silhouette/parts; `weapon_pose.hpp` right shoulder + slot-aware mounts; `arm_pose.hpp` `armMotion` reload. Tests: `loadout_test`, `weapon_test`, `weapon_shape_test`, `weapon_pose_test`, `arm_pose_test`, `grenade_test`.
2. Wire: `sync/serialization` (version 19, fields, ranges), `net/messages` (six weapon bytes); tests.
3. `physics/grapple.{hpp,cpp}` + `grapple_test`.
4. `physics_world.cpp` step() (fire gate, arm gating, grapple launch, decay); `world_step.cpp` grapple cast; `physics_world_test`, `replay_test` fixture.
5. Input: `EgoContext::arm_item`, `ego_context.cpp`, `keymap.cpp`; `keymap_test`.
6. App/config: `game_config` + fields + `default.loadouts.cfg`, `loadout_config`, `loadout_screen`, `loadout_stats`; tests.
7. Render: trail window/retention, `fireTone`, `addGrappleLine`/`drawGrappleLine`, HUD arm row + occupied loops, `armFillFraction`; `hud_test`, `hud_bar_values_test`.
8. KEYS.md; `scripts/dependency-graph.sh --check`; `bazel test //...`.

Steps 5–7 are disjoint from 3–4 and may run in parallel once 1–2 are in. Nothing here touches PLAN-out-of-bounds-grid files.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (draft, CSV row, existing table, developer decision, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; no include cycle (`grapple.hpp` in `:sim` includes `:types` + `world`).
- [x] Simulation invariants hold: pure `step()`/`stepWorld`, int mm/ns state, no wall-clock; the cast is a pure function of state + map solids.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not verified by the planner: the exact `sweptStructureContacts` substep resolution (the contract only promises "nearest hit within one substep"); whether the 2D backend's arm drawing exposes the hand point without duplicating `armPose` (it calls `armPose` itself at `renderer.cpp` L949, so the same call serves the line).
