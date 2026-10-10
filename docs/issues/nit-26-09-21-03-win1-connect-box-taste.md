# Connecting box: checklist reads as a claim, width jump, no dim

Area: hud/ui
Where: src/unbound/app/connect_progress.cpp, app/shell_panels.cpp drawConnectingBox, main.cpp

The four checklist lines in the connecting box look like the status line above them (same colour, indent, no marker, no heading), so "host running and on the same release" reads as a claim, not a thing to check; add markers or dimming (a heading would break `connectHintLines`' "exactly four lines" contract). The box grows from about 240 to 560 px wide at 5 s and the first line jumps left; use a constant width. No dim behind the connecting box although config and loadout dim (`main.cpp` near the `k_connecting` draw).
