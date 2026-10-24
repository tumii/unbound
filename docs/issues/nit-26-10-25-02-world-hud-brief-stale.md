# HudState::world_hud brief names only the minimap

Area: render/hud
Where: `src/unbound/render/view_state.hpp` `HudState::world_hud`

The `\brief` calls `world_hud` "the gate for the `minimap` element type"; it also gates `compass`, the spectator `score`, and `fps`/`ping` (`hudElementSceneGateOk` in `render/hud.hpp` is the full list).

Done when the brief points at `hudElementSceneGateOk` instead of naming one type.
