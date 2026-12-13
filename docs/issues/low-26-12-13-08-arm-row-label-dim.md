# Arm row label reads dim in the weapons element

Area: hud
Where: weapons element row labels (`src/unbound/render/hud.cpp`, next to ISSUE 26-12-07-16)

- [ ] A railgun light with the arm (F) row lit draws that row's label ("Railgun") in dim grey, unlike the white label of a lit hand-weapon row such as "Disc Launcher M"; it is unreadable at 720p (art critic on the video 08 3c footage, first person at 1536x1080).
- [ ] A medium carrying the flag shows the F row as "Flag" with a solid red bar, but the row is not lit (the lit box stays on the held weapon's row) and its grey label is near invisible over the panel.

Done when a lit arm row's label reads as white as a lit hand-weapon row, and the carried flag's row is readable at 720p, judged on first-person shots of both suits.
