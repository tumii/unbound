# move the projectile palette to unbound/common, stop render leaves taking the whole PlayerState

Goal: `render:overcharge_visual` and `render:hurt_ring` depend on neither `world` nor `physics`, and the three rules marked TEMPORARY at the end of `scripts/dependency_rules.txt` are deleted. `scripts/dependency-graph.sh --check` stays green.

## 1. projectile palette -> //unbound/common

* `src/unbound/world/projectile_palette.hpp` includes only `unbound/common/color.hpp` and `unbound/common/weapon/{payloads,weapons}.hpp`; its target depends only on `//unbound/common:color` and `:weapon`. Nothing in it is `world`. Move header, target and `projectile_palette_test.cc` to `//unbound/common` (under `weapon/`, since it reads the weapon tables; next to `color.hpp` would make `color` depend on `weapon`).
* consumers to repoint: `render:visuals`, `render:overcharge_visual`, `ui` (`session_derivations`), `serve` (`config_server`), `tools/scene_viewer`, the comment in `unbound/common/weapon/projectiles.hpp`.
* slight refactor while there: `ProjectileHue` is a `ColorF32` without alpha. Check whether it can go and the functions (`payloadHue`, `projectileHue`, `weaponHue`, `projectileDisplayHue`, `k_shock_hue`) return `ColorF32` (or `Color`) directly, so `hueFromColor` and the render side's `hueToColor` disappear. `k_overcharge_color` in `overcharge_visual.hpp` then is just the shock payload's `Color`, no `* 255 + 0.5` round trip.
* the browser colour table in `config_server.cpp` must come out byte-identical.

## 2. overcharge_visual: a bool instead of PlayerState

* `overchargeBlinkOn(PlayerState const&, TickPoint)` reads exactly one thing from the state: `isOvercharged(state)`, i.e. `vitals.overcharge_remaining_ns > 0`. If we need a bool, why get the whole header: make it `overchargeBlinkOn(bool overcharged, TickPoint now)`.
* four call sites, all already hold the state: `hud.cpp` (1), `renderer.cpp` (1), `renderer3d_impl.cpp` (2).
* drops `physics/state.hpp` from `overcharge_visual.hpp` and `//src/unbound/physics:types` from the target.

## 3. hurt_ring: values instead of PlayerState

Same pattern. `hurt_ring.hpp` is otherwise pure ring geometry; three functions take the state and read three fields of `vitals`:

* `hurtRingAlpha(state, now)`: `last_damage` (optional tick) and `armor > 0`
* `overchargeRingAlpha(state)`: `isOvercharged(state)` and `armor > 0`
* `overchargeRingVertexAlpha(state, t)`: forwards to the one above

Pass `std::optional<TickPoint> last_damage`, `bool alive`, `bool overcharged` (or the already computed ring alpha for the vertex function). Only caller is `hud.cpp`'s ring draw (~l. 488-495). Drops `physics` from the target; `core` stays for `TickPoint`/`NanosecondI64`.

## done when

* the three TEMPORARY rules and their comment are gone from `scripts/dependency_rules.txt`, plus `render:overcharge_visual -> common` (and whatever the palette move needs) added
* ISSUES "Disallowed edge `render:overcharge_visual -> world`" closed; nothing drawn changes (no art critic needed)
