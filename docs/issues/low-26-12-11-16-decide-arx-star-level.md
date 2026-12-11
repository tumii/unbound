# Decide: is star level 0.4 right on arx_novena_ta, and should stars fade near the sun?
Area: render-3d, maps
Where: `maps/arx_novena_ta_source/arx_novena_ta.json` and `maps/ta_arx_novena_source/ta_arx_novena.json` `skybox.stars`; `src/unbound/render/sky.hpp` `starLevel`, `drawsStars`

On `arx_novena_ta` a player sees a dusk sky with a low orange sun and faint stars. The stars may be too faint to notice, and some sit right beside the sun disc, where no star would show at dusk.
The map's manifest sets `skybox.stars` to 0.4; `starLevel` blends each star white over the sky by that weight, independent of the sun (`render/sky.hpp`: "Independent of ... the sun"). Stars are drawn the same everywhere on the sky.
Options: (1) keep 0.4; (2) raise the level in the manifest (for example 0.6) if the stars do not read; (3) in addition fade stars by their angle to the sun disc, so none sits beside it (a sky shader change). Judged at P-REN-114.
