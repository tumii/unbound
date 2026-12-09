# Playback command queue

Area: replay
Where: playback command buffer

Playback command queue. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) One-latest-command playback buffer loses a command: The playback command buffer keeps only the latest command; two presses within one 10 ms iteration lose one. A queue fixes it (applies to spooling and replay playback).
