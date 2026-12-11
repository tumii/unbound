# Lesson speed mark loses contrast over pale terrain

Area: tools
Where: `tools/capture/advent/lesson.py` `mark_svg`

The speed mark (fast-forward or slow symbol and its label, e.g. `x2`) is flat `#ffffff` at 85 % opacity with no dark edge or shadow. Over night sky it reads well; where the symbol crosses light-grey ridges or a bright sky in the capture's top-right corner, its outline loses most of its contrast (art critic, stills of the mark over video 06 grid and split frames).

Done when the mark keeps the symbol and label crisp against any background (a thin dark rim or soft shadow, as broadcast overlays use), judged on a split frame with pale terrain behind the mark box.
