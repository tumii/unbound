# Melee crosshair: header include and route doc

Area: render, serve
Where: `src/unbound/render/hud_layout.hpp` (include of `weapons.hpp`), `src/unbound/serve/config_server.hpp` (`/crosshair_selectors` route doc)

- (a) `hud_layout.hpp` includes `common/weapon/weapons.hpp` only for a Doxygen mention of `isMeleeWeapon`; the use is in `hud_layout.cpp`, which should include it itself. The header has about 200 reverse dependencies.
- (b) The `/crosshair_selectors` route doc does not say that a row's `token` is `weapon::name(type)`; the route test relies on it.

Done when both are fixed.
