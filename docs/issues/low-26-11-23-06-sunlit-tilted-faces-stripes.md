# Sunlit tilted faces show fine stripes

Area: render (sun shadow)
Where: `src/unbound/render/shadow_map.hpp`

On `ta_arx_novena` team 2's base, sunlit tapered faces show thin parallel bands and smeared streaks far finer than the 1 m grid (`generated/sv/classic-ta-shape-fit/arx_t2_twin`, about (1010-1120, 300-500) and (1050-1280, 470-600)); the same faces in shadow on team 1 look flat. Likely shadow acne or shading banding on tilted faces, which TA maps now carry in numbers.

Done when a sunlit tapered face renders as one even shade at that camera.
