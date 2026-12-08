# The buckler block flare shows at the wielder's body, not where the round meets the dome

Area: render-effects
Where: `src/unbound/render/buckler_flash.hpp`; the block event carries the wielder's position (`src/unbound/physics/buckler_block.cpp`)

In the advent 05 feature `behind` shot (`tools/capture/advent/05/feature.sh`), each pistol tracer passes through the dome surface and ends beside the medium's body; the block flare is a soft yellow smudge low inside the dome near the legs. From behind the rounds seem to get through the buckler. The trace records `buckler_block` at the medium's own position.
Done when a blocked round visibly stops and flares on the dome surface facing the shooter in a 1080p capture.
