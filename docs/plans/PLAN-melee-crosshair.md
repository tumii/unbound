# PLAN-melee-crosshair: no crosshair while melee is active

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-11.md ("use an empty crosshair while melee active (swinging, holding lance, having melee slot selected; not while holding buckler up)")
Concept sources: guidance/unbound - weapons - public summary.csv row "melee weapons are mounted to left arm, always ready" (melee aims with the body, not with a reticle). No deviation file touches crosshairs.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Melee fires nothing, so a gun reticle while swinging, while the speed lance is out or with the melee slot selected suggests an aim point that does not exist. The crosshair goes empty in exactly those states, and stays while the buckler is up (the guns still fire with the buckler raised). A player who wants a melee reticle can still add a `weapon:<melee>` or `family:<melee>` group to their crosshair file.

## Scope

- In: a pure rule `render::crosshairWeapon(PlayerState)` choosing the weapon the crosshair follows; `crosshairCandidates` drops `default` for a melee-category weapon; the 3D/2D HUD crosshair and the 2D cursor gate use the new rule; the hurt ring keeps drawing while the crosshair is empty; the config page's preview cascade and `/crosshair_selectors` follow the same rule.
- Developer decision: the melee slot selected empties the crosshair also with the buckler held down; a raised buckler never empties it.
- Out: a melee reticle in `configs/default.crosshair.cfg` (none is shipped; the point is "empty"); the melee HUD row (ISSUE 26-09-03-01); any change to melee rules or to `currentWeapon`.

## Current state (code at `ca9018e`)

- `src/unbound/render/hud_layout.hpp:385-428` (`//src/unbound/render:hud_layout`, deps `:hud_row_geometry`, `//unbound/common:weapon`): `crosshairCandidates(std::optional<weapon::WeaponType>)` returns `weapon:<name>`, `family:<family>`, `kind:<projectile>` (only when `firing.pellets > 0`), `kind:grenade` after a launcher grenade, then always `default`; `{"default"}` for `nullopt`/`k_none`. `resolveCrosshairGroup(set, weapon)` returns the first candidate with an enabled element, else `""`. Implementation `hud_layout.cpp:976-1056`.
- `src/unbound/render/hud.cpp:1133-1160` `drawCrosshairElement`: `weapon = currentWeapon(hud_state.snapshot)` when `has_player_state`; `if (group.empty()) return;` comes BEFORE `drawHurtRing`, so an empty group would also drop the hurt ring. Doc of the `crosshair` element in `render/hud.hpp:104-112`.
- `src/unbound/render/renderer2d_impl.cpp:50-56` `drawsCrosshair` resolves the same group with `currentWeapon`; line 235 hides the OS mouse cursor only while it returns true.
- Melee state (`unbound/kinematics`, visible to `//src`): `bucklerUp(state)` (`buckler.hpp:24`, target `:buckler`), `speedLanceOut(state)` (`left_hand.hpp:19`, target `:left_hand`), `state.live.melee.swing_remaining_ns` (`unbound/state/agent.hpp:298`, a swing stays out after a switch away from melee), `currentWeapon(s)` (`agent_queries.hpp:12`). The melee slot is `InventorySlot::k_melee` (`unbound/game/loadout.hpp`); with it current, fire deploys the buckler or lance (`physics/melee_step.hpp` `takeMelee`).
- Melee weapons: `isMeleeWeapon(t)` (`unbound/common/weapon/weapons.hpp:783`): sword, shock_baton, speed_lance, buckler (families equal their names). All have `firing.pellets == 0`.
- Browser: `src/unbound/serve/config_server.cpp:270-296` `crosshairSelectorsJson` (route doc `config_server.hpp:217-220`); `config_page/config_page.html:600-609` `crosshairCandidatesFor` mirrors the cascade and always appends `default`; `populateCrosshairAddLevelSelect` (1039) offers `weapon:`/`family:`/`kind:`.
- Issues: none open on this behaviour (`grep -l crosshair docs/issues`: 26-09-12-00 rendering fixes, 26-09-30-26 spectator config line; neither touched).

## Design

New leaf header `src/unbound/render/crosshair_weapon.hpp` (header-only, target `//src/unbound/render:crosshair_weapon`, deps `//unbound/kinematics:agent_queries`, `//unbound/kinematics:buckler`, `//unbound/kinematics:left_hand`, `//unbound/common:weapon`, `//unbound/game:loadout`, `//unbound/state:agent`). New edge render -> kinematics already exists (`:hud` depends on `//unbound/kinematics:agent_queries`); no MAP change.

Rule, in this order:
1. `bucklerUp(s)`: the current weapon, except a melee-category current weapon (the buckler's own slot) gives `k_none` (so `default` draws).
2. else a swing out (`swing_remaining_ns > 0`) or `speedLanceOut(s)`: the melee slot's weapon.
3. else `currentWeapon(s)` (the melee slot current gives the melee weapon).

`crosshairCandidates(w)` for `isMeleeWeapon(w)`: `{"weapon:<name>", "family:<family>"}`, no `kind:`, no `default`. So with the shipped file a melee weapon resolves to `""` and nothing draws.

Callers: `drawCrosshairElement` and `drawsCrosshair` pass `crosshairWeapon(hud_state.snapshot)` (still `nullopt` without `has_player_state`). `drawCrosshairElement` draws the hurt ring whenever `has_player_state`, at the same centre, also when the group is empty. In 2D the OS cursor shows while the crosshair is empty (it is the aim mark there); decided, not a bug.

Config page: `/crosshair_selectors` rows gain `"melee": true|false` (`isMeleeWeapon`). `crosshairCandidatesFor` omits `default` when `w.melee`. The add-level select is unchanged (it already offers `weapon:`/`family:`).

No sim, wire, map or config-key change. No KEYS.md change.

### Public API sketch

```cpp
// src/unbound/render/crosshair_weapon.hpp
namespace unbound::render {

/// \brief The weapon whose crosshair group `s` shows (feed it to resolveCrosshairGroup).
/// \pre `s.live.slots.current < k_inventory_slot_count`.
/// \detail In this order: (1) `bucklerUp(s)`: `currentWeapon(s)`, or `weapon::WeaponType::k_none`
///   when that is a melee-category weapon (`isMeleeWeapon`); (2) otherwise, when
///   `s.live.melee.swing_remaining_ns > 0` or `speedLanceOut(s)`: the melee slot's weapon
///   `s.spawn.loadout.weapons[InventorySlot::k_melee]`, whatever slot is current; (3) otherwise
///   `currentWeapon(s)`. So a raised buckler always shows a gun's or the default crosshair, a swing
///   or a deployed lance always shows the melee weapon's, and the melee slot selected with nothing
///   out shows its weapon's (the buckler held down included). Pure.
[[nodiscard]] weapon::WeaponType crosshairWeapon(PlayerState const& s);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/hud_layout.hpp (changed doc and behaviour, same signature)
/// \brief The selector groups that may draw for `weapon`, most specific first:
///   `weapon:<weapon::name>`, `family:<weapon::describe(t).family>`, `kind:<weapon::name of
///   weapon::projectile(w)>` (only when `weapon::describe(w).firing.pellets > 0`; a
///   `k_launcher_grenade` weapon adds `kind:grenade` right after it), then `default`, except for
///   a melee-category weapon (`weapon::isMeleeWeapon`): its list is exactly
///   {`weapon:<name>`, `family:<family>`}, without `default`, so it draws nothing unless the
///   set carries one of those groups. For `std::nullopt` or `weapon::WeaponType::k_none` the
///   list is {"default"}. Pure.
[[nodiscard]] std::vector<std::string> crosshairCandidates(
    std::optional<weapon::WeaponType> weapon);
```

`render/hud.hpp` `crosshair` element doc: "`weapon` is `render::crosshairWeapon(hud_state.snapshot)` (render/crosshair_weapon.hpp) when `has_player_state`, else `std::nullopt`"; "the hurt ring draws whenever `has_player_state`, also when no group resolves".

`config_server.hpp` route doc: `GET /crosshair_selectors  JSON {"weapons":[{"token","family","kind"|null,"name","melee"},…]}`, `"melee"` true exactly for `weapon::isMeleeWeapon(type)`; a melee row's cascade has no `default`.

### Blast radius

| Header / file | Target | rdeps |
|---|---|---|
| `render/hud_layout.hpp` (doc only) | `//src/unbound/render:hud_layout` | 208 |
| `render/crosshair_weapon.hpp` (new) | `//src/unbound/render:crosshair_weapon` | 0 today |
| `render/hud.hpp`, `hud.cpp` | `//src/unbound/render:hud` | 16 |
| `renderer2d_impl.cpp` | render backend | (cpp only) |
| `serve/config_server.hpp/.cpp`, `config_page.html` | `//src/unbound/serve:*` | 30 for the package |

The `hud_layout.hpp` edit is comment-only and gets its own step with the `.cpp` change. Size: 8 files, 2 modules (render, serve), about 40 coder turns.

### Derived data

None: no sim, kernel hash, snapshot, map or config format change. `configs/default.crosshair.cfg` unchanged; `defaultCrosshairLines()` unchanged.

## Acceptance criteria

- `crosshairCandidates(w)` for each of sword, shock_baton, speed_lance, buckler returns exactly `{"weapon:<name>", "family:<family>"}`; for every non-melee weapon the list is as before (ends in `default`).
- `crosshairWeapon` follows the three-step rule for every melee weapon in the melee slot and every current slot.
- `drawCrosshairElement` and `drawsCrosshair` both read `crosshairWeapon`; `drawHurtRing` is reached when the group is empty (read in the diff).
- `/crosshair_selectors` carries `"melee"` on every row, true exactly for the four melee weapons; `crosshairCandidatesFor` in `config_page.html` drops `default` for those rows.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- `crosshairWeapon` (`crosshair_weapon_test.cc`, build states by hand): classes
  - gun slot current, nothing out -> `currentWeapon`;
  - melee slot current, nothing out -> the melee slot's weapon, for each melee weapon including the buckler (deployed false);
  - swing out (`swing_remaining_ns` 1 ns and a large value) with a gun slot current -> the melee slot's weapon; boundary: `swing_remaining_ns == 0` -> `currentWeapon`;
  - speed lance deployed, any slot -> `k_speed_lance`; `deployed` true with a sword in the melee slot -> not lance-out, rule (3) (or (2) only if a swing is out);
  - buckler deployed with a gun slot current -> that gun; with the melee slot current -> `k_none`; buckler deployed and a stale swing value -> rule (1) wins.
- `crosshairCandidates`: each melee weapon gives its two entries, no `default`; a launcher-grenade weapon and a plain gun keep their lists; `nullopt`/`k_none` -> {"default"}.
- `resolveCrosshairGroup`: the shipped default set and a melee weapon -> `""`; a set with an enabled `weapon:sword` element and `k_sword` -> `"weapon:sword"`; a set with only a disabled `family:sword` element -> `""`.
- `/crosshair_selectors` JSON (through the config server test seam that already tests the route): every row has `melee`; true exactly for `isMeleeWeapon`.
- Smoke: `drawHudLayout` is ImGui-bound; no smoke beyond the above. Must not test: crosshair pixel positions, colours, the default file's coordinates.

## Playtest steps

- P-HUD-45 Melee crosshair, 3D first person, 1280x720 and 1920x1080, `./play` local, loadout with a sword, then with the speed lance, then with the buckler.
  - Correct: the gun's crosshair while a gun is out; select the melee slot: no crosshair (sword, lance, buckler alike); press the melee key with a gun selected: the crosshair goes for the swing and comes back after it; hold the lance out: none; raise the buckler (gun selected or melee slot selected): a crosshair (the gun's, or the plain cross on the melee slot). The hurt ring still shows when hit during a swing.
  - Wrong: a crosshair during a swing or with the lance out; no crosshair while the buckler is up; the hurt ring missing while the crosshair is empty.
  - Same in a first-person spectator follow of a bot with melee. In 2D (C): the OS cursor shows in place of the crosshair while melee is active (decided).
  - `./play --configure`, crosshair tab, preview weapon "Sword": the preview shows no crosshair until a `weapon:sword` line is added.

## Sequencing

1. `hud_layout.hpp` doc + `hud_layout.cpp` melee branch in `crosshairCandidates`. Builds alone.
2. New `crosshair_weapon.hpp` and its BUILD target. Builds alone.
3. `hud.cpp`/`hud.hpp` (weapon from `crosshairWeapon`, hurt ring before the empty-group return), BUILD dep on `:crosshair_weapon`; `renderer2d_impl.cpp` `drawsCrosshair` and its target's dep.
4. `config_server.cpp/.hpp` `"melee"` field; `config_page.html` cascade.

Disjoint from `PLAN-buckler-capsule-shell` and `PLAN-melee-line-of-sight` files; can run in parallel with both.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no tuning numbers in this plan).
- [x] Every "Current state" claim is cited from code read at `ca9018e`.
- [x] No geometric premise; no probe needed. Derived data: none.
- [x] P-HUD-45 is free (last P-HUD-44); no issue IDs closed.
- [x] No new dependency edge kind; render already depends on `//unbound/kinematics`.
- [x] Blast radius filled; the shared header edit is comment-only in step 1.
- [x] No sim change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
