# PLAN-impaler: crossbow bolts, magazines and the reload key

Status: ready
High pair: yes (the magazine rule touches `step()`'s fire path, the input wire format, the HUD and the pose code at once)
Sequence: 4 of 8 from `misc-loadouts-weapons.md` (after PLAN-shuriken-launcher).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("add impaler (and explosive tip impaler), a new weapon type: has magazine size ... add manual reload key 'r' by default, to trigger this on non-empty magazine, empty or off-hand triggers automatic reload; projectiles are small arrows, take values from csv; visually ... crossbows can be approximated as long flat boxes, overhanging perpendicular to the main box; use red for ex-tip and white-red for direct-hit variant")
Concept sources: csvs/unbound - numbers - weapons.csv rows "small impaler,s,arced highly-aerodynamic,375,fast burst/slow,medium+,-,2" / "medium impaler ... high-,-,4" / "large impaler ... high,-,6" / "small ex-tip impaler,s,...,medium,small,2,small direct hit dmg" / "medium ex-tip ... medium+,small,4" / "large ex-tip ... high-,small,6"; csvs/unbound - weapons - public summary.csv "impaler: arrow projectile(s) (low arc, medium velocity); available with or without explosive tips; first does good direct-hit damage, but has no splash, latter has small splash (direct hit gives small extra damage); high rof but long reload; best at burst damage", "(small) dual crossbow (top+bottom) - after top fired, bottom spins top, counterclock-wise", "(medium) quadruple crossbow (top+bottom+left+right) - after top and bottom shot, left spins top, ccw", "(large) sextuple crossbow (every 2 hours) - spins 6, then 8 then 6 then 8 o'clock to top"; csvs/unbound - gunplay.csv "shoot, reload, weapon 1-5: business as usual", "only some weapons have actual magazines", "off-hand reload: weapons you are not currently holding are reloaded at half-speed".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The first magazine weapon: an impaler fires its whole magazine as a fast burst, then reloads for a long time -- "best at burst damage" -- in two families (direct-hit bolts, explosive-tip bolts) and three sizes each. With it come the general magazine mechanic in `step()`, the reload key, and a HUD reading, so later magazine weapons (pistols, assault rifles in the CSV) are data rows.

## Scope

- In: `ProjectileKind::k_bolt` / `k_bolt_ex` (physics, yield, palette, tokens, sounds); six `WeaponType` rows; `WeaponSpec::magazine`/`magazine_reload`; `PlayerState::magazine_rounds`/`magazine_reload_remaining`; the fire/reload rules in `step()`; `PlayerInputState::reload_pressed`, `InputAction::k_reload`, `bind_reload` (R); HUD weapon-row magazine text and reload fill; `WeaponPart::roll_rad` and rolled spinning parts; crossbow parts; bolt body rendering (3D oriented cylinder); `nominalDps` magazine cycle; wire bump; KEYS.md; tests; scenes.
- Out: bolts sticking into surfaces (visual follow-up -> ISSUES); the tutorial key picker asking for R; a magazine for any existing weapon; per-loadout inheritance; the "arm as a slot" HUD redesign.

## Current state

- `physics/physics_world.cpp` ~L1360-1395 (`step()`): passive reload decays every slot's `slot_cooldown_remaining` (equipped 1.0x, others 0.5x); fire decision = `!melee_locks && (automatic ? fire_held : fire_pressed) && cooldown <= 0 && railgun_has_ammo`; a fire resets that slot's cooldown to `fire_cooldown`.
- `physics/state.hpp`: `PlayerState::slot_cooldown_remaining[6]`, `current_slot`; `PlayerInputState{fire_held, fire_pressed, melee_pressed, throw_held, desired_slot, ...}`.
- `input/keymap.hpp` `InputAction` (32 values incl. `k_count`), `KeyMapper::map` (rising edges for fire/melee); `config/game_config.hpp` `Binding bind_*`; `game_config_fields.cpp` descriptor rows; `app/main.cpp` `resolveAction(config.bind_melee, ...)`; `configs/default.input.cfg`; `docs/KEYS.md`.
- `sync/serialization.cpp` L366-390 encodes `PlayerInputState` fields in order; snapshot format 27 after PLAN-shuriken.
- `render/hud.cpp` `drawWeaponsElement`: per occupied slot `draw_row(index, name, is_active, reload_fraction, colour, key_label)` with `reload_fraction = 1 - remaining/fire_cooldown`.
- `physics/weapon_shape.hpp`: `WeaponPart{shape, offset, half_extents, spins, spin_axis_offset}`, `weaponParts(type)`, `k_weapon_part_max = 9`, `chaingunBarrelCount`; `physics/weapon_pose.hpp` `weaponPartPoses(envelope, type, spin_rad)` rotates a spinning part's OFFSET about the spin axis but keeps the envelope basis; `chaingunSpinAngle(state, slot)`.
- `render/renderer3d_impl.cpp`: non-disc kinds draw a sphere at the head; `render/disc_pose.hpp` (`:disc_pose` target).
- `physics/weapon_rating.hpp` (PLAN-weapons-rating-baseline): `nominalDps = pellets * shot / cooldown`.

## Design

Modules: `physics` (`:types` leaves + `physics_world.cpp`), `input:keymap`, `config`, `app/main.cpp`, `sync`, `render` (`hud_bar_values`, `hud.cpp`, `bolt_pose.hpp` in the `:disc_pose` target, both backends), `audio`, `world` (palette), docs. No new dependency edge.

### Projectiles

- `k_bolt` = index 7, `k_bolt_ex` = 8; `k_projectile_kind_count = 9`; hues: bolt `{1.0f, 0.85f, 0.85f}` (draft "white-red"), bolt_ex `{0.9f, 0.1f, 0.1f}` (draft "red"). Tokens `bolt` / `bolt_ex`; names `impaler` / `ex-tip impaler` (kill lines).
- Physics (both): radius 40 mm, mass 0.3 kg, restitution 0, drag `2e-8/mm` (CSV "highly-aerodynamic": between the disc's 1e-8 and the chaingun round's 5e-8), gravity true (CSV "arced"). Launch speed 104'166.67 mm/s (CSV 375 kp/h).
- Yield: bolt {lifetime 4 s, no bounce, no explosion}; bolt_ex {4 s, no bounce, explosion radius 3000 mm (CSV "small" splash: two-thirds of the disc's 4500), peak impulse 500'000 kg·mm/s, peak damage 400}.
- `isSmall`: both bolts are NOT small (they collide with other large bodies; a chaingun round detonates a bolt_ex per the existing small-vs-exploding rule -- acceptable, it is "a slow explosive").

### Weapons

Rows inserted after `k_shuriken_launcher_l`, in this order: `k_impaler_s/m/l`, `k_impaler_ex_s/m/l` (`k_weapon_type_count = 27`). Tokens `impaler_s..`, `impaler_ex_s..`; families `impaler`, `impaler_ex`; names "Impaler S/M/L", "Ex-Tip Impaler S/M/L"; categories small/medium/large; `automatic false` (each press fires one bolt; the burst is the player mashing or -- decision -- `automatic true` so holding fire empties the magazine at the burst interval: choose `automatic true`, CSV "fast burst"); `fire_cooldown = 150'000'000 ns` (the burst interval, engineering); `magazine 2/4/6` (CSV); `magazine_reload 1'500 / 2'000 / 2'500 ms` (engineering, "long reload"); `profile k_direct_impact` (impaler) / `k_explosive` (ex-tip).
- Damage seeds (rating targets impaler 1000/1250/1500, ex-tip 750/937/1125 -- see `nominalDps` below): impaler `flat_hit_damage 700` all sizes (`damage_percent 100`); ex-tip `flat_hit_damage 100` (CSV "small direct hit dmg"), `damage_percent 150 / 140 / 150`. The coder tunes `flat_hit_damage`/`damage_percent` (never the magazine or reload) until `weapon_rating_test` passes.
- `nominalDps` for `magazine > 0`: `magazine * nominalShotDamage / cycle_s` with `cycle_s = (magazine - 1) * fire_cooldown_s + magazine_reload_s` (a full burst then a full reload).

### Magazine rule (`step()`)

New `PlayerState` fields (authoritative, on the wire, indexed by `InventorySlot`): `std::array<std::uint8_t, 6> magazine_rounds{}` and `std::array<NanosecondI64, 6> magazine_reload_remaining{}`. Spawn (`makeSpawnState`/`GameServer::spawnAgent` wherever `weapons` is stamped; `resetAgent` too): `magazine_rounds[i] = weaponSpec(weapons[i]).magazine` (0 for non-magazine rows), reload 0.

Per tick, for every slot i with `weaponSpec(weapons[i]).magazine > 0` (others: both fields stay 0 and nothing below runs):
1. Decay: `magazine_reload_remaining[i] -= dt * (i == current_slot ? 1.0 : 0.5)` floored at 0 (same rates as passive reload); on reaching 0 from > 0: `magazine_rounds[i] = magazine`.
2. Start a reload (set `magazine_reload_remaining[i] = magazine_reload`) when it is 0 and one of: (a) `magazine_rounds[i] == 0` (empty); (b) `i != current_slot && magazine_rounds[i] < magazine` (off-hand); (c) `i == current_slot && input.reload_pressed && magazine_rounds[i] < magazine` (manual). A manual press on a full magazine or during a running reload does nothing.
3. Fire (equipped slot only): the existing rule additionally requires `magazine_rounds[i] > 0 && magazine_reload_remaining[i] == 0`; a fire decrements `magazine_rounds[i]`.

Order inside `step()`: decay (1) and the start rule (2) run before the fire decision, using `prev`'s values; a reload that starts this tick therefore blocks a fire this tick; a fire that empties the magazine starts the reload on the NEXT tick (rule 2a sees rounds 0 then). Reloads are never interrupted; switching slots only changes the rate. `GameServer::replaceLoadout`/`resetAgent` re-stamp the fields from the new weapons.

### Input

- `PlayerInputState::reload_pressed` (edge; the mapper's rising edge of `k_reload`), encoded after `desired_slot` in `serializeInput`/`deserializeInput`.
- `InputAction::k_reload` (before `k_fov_hold_in`); `KeyMapper::map` sets `reload_pressed` on the rising edge (like `melee_pressed`); `reset()` forgets it.
- `Binding bind_reload{"R", ""}` in `GameConfig` after `bind_melee`; descriptor row `"bind_reload"`; `configs/default.input.cfg` `bind_reload = R`; `main.cpp` `resolveAction(config.bind_reload, action_binding(InputAction::k_reload))`; `key_picker.cpp` NOT changed; KEYS.md row "Reload (manual; magazine weapons only, when the held magazine is not full) | `bind_reload` | R".
- scene_script: new instantaneous action `reload` (`SceneAction::Kind::k_reload` -> `reload_pressed`).

### HUD

- `render/hud_bar_values.hpp`: `weaponRowFill(snap, slot)` and `weaponRowMagazineText(snap, slot)` (below); `hud.cpp` uses them instead of the inline `reload_fraction`, and appends the magazine text after the weapon name (`"Impaler M 3/4"`).

### Visuals

- `WeaponPart` gains `double roll_rad = 0.0` (rotation of the part's own right/up basis about `forward`, right-hand rule). `weaponPartPoses`: a part's basis is rolled by `roll_rad + (spins ? spin_rad : 0)` (`right' = right cos a + up sin a`, `up' = -right sin a + up cos a`); the offset rotation stays as today. Chaingun barrels (cylinders along `forward`) are unaffected in shape by the basis roll (their axis is `forward`) -- pinned by a test.
- Crossbow parts (every part `spins = true`, `spin_axis_offset = 0`): one main box (the stock) `{half 30, 30, half_length}` at offset 0, plus `limbs` flat boxes: S 2 limbs at roll 0 and pi (top/bottom), M 4 at 0, pi/2, pi, 3pi/2, L 6 at k*pi/3. A limb: `half_extents {limb_half_span, 8 mm, 25 mm}` (long along its own `right`, thin along `up`, short along `forward`), offset `{0, limb_radius, limb_forward}` in the part's rolled frame -- i.e. the limb sits `limb_radius` out along its rolled `up` and spans perpendicular to it ("overhanging perpendicular to the main box"). `limb_half_span` 180/220/260 mm, `limb_radius` 60/70/80 mm, `limb_forward` 120/150/180 mm. Envelope `weaponBoxHalfExtents`: S `{190, 190, 220}`, M `{230, 230, 260}`, L `{270, 270, 300}` (so every limb at any spin lies inside: span + radius <= half width). Ex-tip rows use the same parts; colour differs through `weaponColor(kind)`. `k_weapon_part_max` becomes 9 still (1 + 6 <= 9).
- Spin: `crossbowSpinAngle(state, slot)`: 0 when the weapon has no magazine; else `step = 2pi / limbs`, `fired = magazine - magazine_rounds[slot]`, `progress = cooldown > 0 ? 1 - slot_cooldown_remaining[slot] / fire_cooldown : 1`, angle = `step * (fired - 1 + progress)` for `fired >= 1`, 0 for `fired == 0`; while `magazine_reload_remaining > 0`: angle = `step * fired` frozen (the crossbow rearms in place); wrapped to [0, 2pi). Sign: counter-clockwise looking along `forward` (CSV "ccw") = positive right-hand angle about `forward`. `weaponPartPoses` callers pass `chaingunSpinAngle + crossbowSpinAngle` (one is always 0).
- Bolt body: `render/bolt_pose.hpp` (`:disc_pose` target; `BoltPose{center_mm, axis, radius_mm 15, half_length_mm 200}` with `axis = normalize(velocity)`, world +x when the speed is below 1 mm/s); 3D draws `addOrientedCylinder` for `k_bolt`/`k_bolt_ex` instead of a sphere; 2D keeps the swept capsule (already reads as a streak). The tracer streak radius uses the physics radius as today.
- Sounds: `fireTone(k_bolt)`/`(k_bolt_ex)`: a short "thwip" (engineering, distinct from every existing kind); explosion of bolt_ex through the existing yield-driven `explosionTone`.
- Wire: `k_snapshot_format_version = 28` (PlayerState arrays; kind count 9; weapon count 27; input format gains one bool -- bump whatever input/hello version constant guards it, see `serialization.hpp`).

### Public API sketch

```cpp
// physics/weapon_table.hpp: WeaponSpec gains
//   std::uint8_t magazine = 0;               // rounds per magazine; 0 = no magazine
//   NanosecondI64 magazine_reload = 0 * ns;  // full-magazine reload time (magazine > 0 only)

/// \brief Whether `t` is a magazine weapon (`weaponSpec(t).magazine > 0`).
[[nodiscard]] constexpr bool hasMagazine(WeaponType t);

// physics/state.hpp: PlayerState gains
//   std::array<std::uint8_t, k_inventory_slot_count> magazine_rounds{};
//   std::array<NanosecondI64, k_inventory_slot_count> magazine_reload_remaining{};
// PlayerInputState gains
//   bool reload_pressed = false;

// physics/physics_world.hpp
/// \brief One slot's magazine tick (pure): the decayed reload timer (rate 1.0 when `equipped`,
///   0.5 otherwise), the refilled rounds when it reaches 0, and a fresh `spec.magazine_reload`
///   when a reload starts: rounds 0, or `!equipped && rounds < magazine`, or `equipped &&
///   reload_pressed && rounds < magazine` -- only while no reload is running. `can_fire` is
///   `rounds > 0 && reload_remaining == 0` AFTER those updates. A row with `magazine == 0`
///   returns `{0, 0, true}` regardless of the inputs.
/// \pre `dt > 0`; `reload_remaining >= 0`; `rounds <= spec.magazine`.
struct MagazineTick {
    std::uint8_t rounds;
    NanosecondI64 reload_remaining;
    bool can_fire;
};
[[nodiscard]] MagazineTick stepMagazine(WeaponSpec const& spec, std::uint8_t rounds,
                                        NanosecondI64 reload_remaining, bool equipped,
                                        bool reload_pressed, NanosecondI64 dt);

// physics/weapon_shape.hpp
//   WeaponPart gains `double roll_rad = 0.0;` (doc above)
/// \brief Number of crossbow limbs: impaler/ex-tip s 2, m 4, l 6; 0 for every other weapon.
[[nodiscard]] constexpr int crossbowLimbCount(WeaponType type);

// physics/weapon_pose.hpp
/// \brief Crossbow spin angle for the weapon in `slot` (see Design "Spin"): 0 for a non-magazine
///   weapon or a full magazine; otherwise `2pi/limbs * (fired - 1 + progress)`, frozen at
///   `2pi/limbs * fired` while the magazine reloads; in [0, 2pi). Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double crossbowSpinAngle(PlayerState const& state, InventorySlot slot);

// physics/weapon_rating.hpp: nominalDps doc gains the magazine cycle sentence (Design).

// input/keymap.hpp: InputAction::k_reload; KeyMapper::map doc: "`reload_pressed` is the rising
//   edge of `k_reload`".

// render/hud_bar_values.hpp
/// \brief The weapon row's fill for `slot`: for a magazine weapon `1 - magazine_reload_remaining /
///   magazine_reload` while reloading, else 1 (the burst interval is not shown); for every other
///   weapon `1 - slot_cooldown_remaining / fire_cooldown` (1 when the cooldown is 0). Clamped to
///   [0, 1]. Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] float weaponRowFill(PlayerState const& snap, std::uint8_t slot);
/// \brief `"<rounds>/<magazine>"` for a magazine weapon in `slot`, "" otherwise. Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] std::string weaponRowMagazineText(PlayerState const& snap, std::uint8_t slot);

// render/bolt_pose.hpp
/// \brief A drawn bolt: centre, unit axis along the velocity (+x when |v| < 1 mm/s), 15 mm
///   radius, 200 mm half length. Pure; defined for every `p`.
struct BoltPose { unbound::Vec3<double> center_mm; unbound::Vec3<double> axis;
                  double radius_mm; double half_length_mm; };
[[nodiscard]] BoltPose boltPose(unbound::ProjectileState const& p);
/// \brief Whether `kind` is drawn with `boltPose`: `k_bolt` or `k_bolt_ex`.
[[nodiscard]] constexpr bool isBoltProjectile(ProjectileKind kind);
```

## Acceptance criteria

- `stepMagazine` implements the six rules above; `step()` calls it once per slot and gates the fire decision on `can_fire`; a fire decrements `magazine_rounds`.
- Holding fire with an impaler M empties 4 bolts in 3 burst intervals, then no bolt for 2.0 s, then 4 again (a `replay_test`/`physics_world_test` scenario).
- Off-hand: an impaler with 1/4 rounds in a non-equipped slot is full after 4.0 s (half rate); manual R while equipped at 3/4 starts a 2.0 s reload; R at 4/4 or mid-reload changes nothing.
- Non-magazine weapons: `magazine_rounds`/`magazine_reload_remaining` stay 0 forever; their fire behaviour is byte-identical to before (replay_test unchanged for the old scenarios).
- `bind_reload` = R end to end (config file, schema, main.cpp, KeyMapper edge, KEYS.md).
- `weapon_rating_test` passes for the six rows with the magazine cycle formula.
- HUD: an equipped impaler row shows "n/m" and a rising fill while reloading; unchanged rows for other weapons.
- Crossbow parts: `weaponParts` returns 1 + limbs parts; every limb lies inside the envelope at every spin angle; `weaponPartPoses` rolls a limb's basis; chaingun part centres and axes are unchanged (byte-identical `weapon_presentation_snapshot_test` for chainguns).
- 3D draws bolts as cylinders along their velocity; palette rows white-red/red.
- Wire 28; `reload_pressed` round-trips.
- KEYS.md updated; ISSUES gets "bolts should stick in surfaces (visual)".
- Scenes: `weapons_h_impaler_l_burst.sh` (heavy, impaler L in slot 4, `fire_hold:1200@100`, `--at 110,400,900,1500,3000`, side camera -- shows the limb spin and the reload freeze); `trace_c_impaler_burst.sh` (agent 1 at 12 m, agent 0 impaler M `aim_at:1 fire_hold:1500@50 --until 4000 --trace -`): exactly 4 `event fire` lines before tick 100 and none between the 4th and `4th + 200` ticks; `--verify-determinism` clean.

## Test contract

- `stepMagazine` classes: `magazine == 0` -> `{0, 0, true}` for any inputs; full + equipped + no press -> unchanged, `can_fire`; rounds 0 -> reload starts (`reload_remaining == magazine_reload`, `can_fire false`); off-hand partial -> starts; equipped partial + press -> starts; equipped partial no press -> no start; press while reloading -> timer just decays; press at full -> nothing; decay equipped `dt` vs off-hand `dt/2`; reaching 0 refills to `magazine`; precondition `rounds > magazine`: undefined (not tested).
- `step()` (physics_world_test): burst-then-reload timeline above; fire blocked on the tick a reload starts; spawn stamps `magazine_rounds` from the loadout; `resetAgent`/`replaceLoadout` restamp.
- `KeyMapper`: `k_reload` rising edge -> `reload_pressed` once; held -> false next frame; `reset()` then still-held -> no edge.
- serialization: input round trip with `reload_pressed` true/false; PlayerState arrays; format 28; kind byte 9 rejected.
- `weaponRowFill`/`weaponRowMagazineText`: magazine weapon reloading (0.5), not reloading (1), text "2/4"; pistol: fill from cooldown, text "".
- `crossbowSpinAngle`: no magazine -> 0; full -> 0; fired 1 mid-cooldown -> in (0, step); reloading with fired 4 (M) -> `4 * step` wrapped == 0 (2pi); monotone over a burst; ccw sign positive.
- `weaponParts`/`weaponPartPoses`: counts 3/5/7; limb inside envelope at spin 0, pi/3, pi/2; roll rotates `right`/`up` (a limb at roll pi/2 has `right` == envelope `up`); chaingun parts unchanged (compare against the pre-change snapshot).
- `boltPose`: axis along velocity; +x fallback; sizes as documented.
- `projectile_test`: bolt drops under gravity (z decreases over 100 ticks at zero pitch); bolt_ex explodes on contact with an `ExplosionEvent` and radius 3000; bolt does not.
- `nominalDps` magazine cycle: impaler S `== 2 * shot / (0.15 + 1.5)` within 1e-6.
- Smoke: the trace scene in `scene_trace_test`.
- Must NOT be tested: burst interval/reload literals beyond the relation tests, limb dimensions, tone frequencies, palette floats.

## Playtest steps

PLAYTEST "Impaler": `./play`, `roam`, `rolling_hills`, heavy with impaler L (slot 4) and ex-tip impaler M (slot 3). Confirm: (1) holding LMB fires 6 bolts in under a second, then the row shows 0/6 and a rising bar for 2.5 s; (2) R with 4/6 reloads; R at 6/6 does nothing; (3) switching to the ex-tip mid-reload and back: the impaler kept reloading (slower); (4) the crossbow limbs spin one step per shot, ccw, and freeze while reloading; (5) bolts arc visibly at 50 m; ex-tip bolts burst red on impact; plain bolts vanish; (6) bolt colours white-red vs red are distinguishable in flight. Wrong: firing during a reload; over-corrected: the reload bar hiding the burst entirely (the 0/6 text must still read).

## Sequencing

1. Data: kinds + palette + properties + weapon rows + `WeaponSpec::magazine/magazine_reload` + `hasMagazine` + rating cycle + tests. Green (no behaviour yet).
2. Sim: `PlayerState` fields, `stepMagazine` + `step()` integration + spawn/reset stamping + `PlayerInputState::reload_pressed` + serialization (format 28) + physics/serialization tests.
3. Input: `InputAction::k_reload`, `KeyMapper`, `bind_reload`, config fields, default.input.cfg, main.cpp, scene_script `reload` action, KEYS.md, keymap/config tests.
4. HUD: `hud_bar_values` helpers + `hud.cpp` + tests.
5. Visuals: `WeaponPart::roll_rad`, crossbow parts, `crossbowSpinAngle`, envelope rows, `bolt_pose`, 3D draw, sounds + tests.
6. Scenes + `scene_trace_test`; ISSUES follow-up line; MAP.md lines.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every new declaration.
- [x] Numbers sourced (CSV magazine sizes/speed/arc; rating targets; engineering values named as such).
- [x] No new dependency edge (`bolt_pose` joins the existing `:disc_pose` target; `hud_bar_values` already depends on `physics:types`).
- [x] `stepWorld` stays pure: the magazine rule is tick-driven state in `PlayerState`; no wall-clock.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
