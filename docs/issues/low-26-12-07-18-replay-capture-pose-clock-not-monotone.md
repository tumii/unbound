# A slowed replay capture's pose clock is not monotone

Area: replay capture
Where: `src/unbound/app/capture_run.cpp` (`CaptureRun::beginFrame`), the replay playback clock

At a slowed capture speed the pose time handed to the renderer steps back by about 1.8 ms between some frames (measured on drop replay 212413 at quarter speed: e.g. 1283445833333 → 1283444000000 ns). The debris field and worker tolerate such steps up to `k_debris_rewind_tolerance_ns`, but any other consumer that treats a backward step as a rewind can still drop state.
Done when consecutive capture frames hand out non-decreasing pose times at every capture speed, with a test of `CaptureRun` at a slowed speed.
