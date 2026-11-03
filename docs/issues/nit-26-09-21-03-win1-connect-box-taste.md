# Connecting box: checklist reads as a claim, width jump, no dim

Area: hud/ui
Where: src/unbound/shell/connect_progress.cpp, app/shell_panels.cpp drawConnectingBox, main.cpp

The four checklist lines in the connecting box look like the status line above them (same colour, indent, no marker, no heading), so "host running and on the same release" reads as a claim, not a thing to check; add markers or dimming (a heading would break `connectHintLines`' "exactly four lines" contract). The box grows from about 240 to 560 px wide at 5 s and the first line jumps left; use a constant width. No dim behind the connecting box although config and loadout dim (`main.cpp` near the `k_connecting` draw).

The join refusal and kick states use the same box: the reason line ("the server is full", "you were kicked") and the instruction line share the waiting state's colour and size, so a refusal reads like a progress message, and mid-session it sits small over the frozen frame with no dim. Set the refused state apart (reason emphasized, dim behind) and keep the box width constant when a refusal follows the 5 s checklist.
