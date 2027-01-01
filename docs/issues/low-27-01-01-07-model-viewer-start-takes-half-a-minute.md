# Model viewer start: back to 10 s once the suits are baked

Area: presentation
Where: `tools/bench/model_viewer_timing.py` (`LIMITS`, `boot`), `buildSuitMeshUpload`

`--model-view` and `--model-shot` take 26 to 33 s to start, nearly all of it in shaping every suit mesh on one thread (`buildSuitMeshUpload(k_high)`). The timing gate therefore allows 60 s. Where the suits are baked at build time the same call takes about 0.25 s and a whole scene viewer start about 6 s.

Done when the suits come baked from the build, the `boot` limit is 10,000 ms again and the timing gate passes with it on both GPUs.
