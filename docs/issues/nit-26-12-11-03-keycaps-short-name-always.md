# Keycaps: the header says long key names are shortened only when they do not fit

Area: hud/ui
Where: `render/keycaps.hpp` `drawKeycaps` Doxygen; `render/keycaps.cpp` `shortKeyName`

The `drawKeycaps` Doxygen says a common long key name (e.g. "Mouse Right") is replaced by its short form "when they do not fit at their drawn font size". `keycaps.cpp` passes every label through `shortKeyName` unconditionally, so the caps always read "RMB", "LCtrl", "LShift", even on a cap wide enough for the full name. A plan carried the false reading into its acceptance text ("UP named Mouse Right").

Done when the header and the code agree: either the comment says the short form is always used, or the code shortens only on overflow.
