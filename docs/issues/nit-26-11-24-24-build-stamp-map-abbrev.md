# Build stamp shortens rock_garden to "rock_den"

Area: render (HUD build stamp)
Where: `src/unbound/render/build_stamp_layout.hpp` and the stamp's map-name shortening

The build stamp's map-name shortening turns `rock_garden` into "rock_den", which reads like a different map (every shot in `generated/sv/unstructured-authoring/`).
Done when every shipped and internal map's short name is recognisable as that map.
