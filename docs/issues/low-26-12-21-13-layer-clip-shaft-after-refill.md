# A shaft listed after a lower refill would cut that floor

Area: render (terrain clips)
Where: `src/unbound/render/layer_clip.hpp` `drawnAt`

`drawnAt` walks every clip of a layer across gaps, so a shaft on base L listed after a refill on base L-1 would cut that floor. No shipped map does this. Done when a shaft only cuts the layers its own base opens.
