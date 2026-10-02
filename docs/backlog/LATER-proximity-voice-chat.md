# proximity voice chat (to be refined)

Split off from `sound-design-pass.md` (stretch goal): high community demand for whizzing by at high speeds and shouting stuff, with Doppler, for meme potential.
The planner judged it not "super easy", so it is not part of PLAN-sound-design-pass.

## Why it is not easy (planner's assessment, 2026-10-02)

* Capture: SDL3 can record on Linux and Windows, but the Bazel-built Linux SDL3 has only the ALSA backend (ISSUES "Bazel-built SDL3 has only X11 + ALSA backends"). Also needed: device choice, permission prompts, echo handling, a push-to-talk key, a mute UI.
* Codec: SDL has none. Raw 16 kHz mono is ~256 kbit/s per talker, so Opus (libopus) would be a new third-party dependency, built for Linux and Windows clang-cl, plus a jitter buffer and loss concealment.
* Transport: a new unreliable, sequenced message pair next to the reliable event stream, over UDP and the WebSocket channel.
* Server relay: host and dedicated server forward frames to receivers in range without decoding, including the listen host's own mic.
* Bandwidth: ~24 kbit/s per talker per receiver (~200 kbit/s down with 8 talkers nearby); server upload grows with talkers × receivers, on top of snapshots.

## What PLAN-sound-design-pass already gives

* The playback side (placement + Doppler on a voice) is cheap once that plan's engine has landed.

## Cheaper alternative to weigh

* Concept row "positional audio for coms, e.g. mumble interface": a Mumble Link writer (shared memory, in `platform/`). Mumble does capture, codec and relay; there is no Doppler.
