# Playback command queue and /restart spool buffer

Area: replay
Where: playback command buffer; /restart, spool buffer

Playback command queue and /restart spool buffer. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) One-latest-command playback buffer loses a command: The playback command buffer keeps only the latest command; two presses within one 10 ms iteration lose one. A queue fixes it (applies to spooling and replay playback).
- [ ] (b) A same-map /restart does not clear the spool buffer; world ticks go backwards inside it: A same-map `/restart` does not clear the buffer; world ticks go backwards inside it (trails handle it). Developer call. Decided: clear the spool buffer on a same-map `/restart`.
