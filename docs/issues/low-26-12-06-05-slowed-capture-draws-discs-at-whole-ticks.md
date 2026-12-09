# A midair disc in a replay capture is not drawn for a stretch and shows no blast

Area: render-effects, capture
Where: the replay capture feed (`session/replay_capture_feed.hpp`) and the live-round drawing in `src/unbound/render/renderer3d_impl.cpp` (`drawProjectiles`)

In `replays/20261202-203218-ubd_rabbit_hole-client-low.replay.ubd` the disc of the 520450 ms midair is not drawn from about 520400 until shortly before it reaches the body, in any camera; it reaches the target with no blast, and the target's hit capsule lights one frame before the disc touches it, while a hit in an earlier clip of the same file shows a cyan blast. A probe (`generated/probe/a1-disc-1/`) shows the recording holds the disc and its explosion, so the loss is downstream of the file; the cause is not established. In a 25 % capture the disc's head freezes at the hit point for about 50 ms (frames from about 106 of a capture from 520000 ms).
Also in `replays/` 211148 file (advent 02 gameplay clip B, `tools/capture/advent/02/gameplay_b.track.ubd`): the disc is drawn up to 210685, about 2 m short of the body, then hangs; the blast is drawn from 210795 although the probe puts the explosion at 210670, centred on the body's old position.
Done when a second probe on the capture feed names the cause, and the capture draws the disc all the way and shows its blast.
