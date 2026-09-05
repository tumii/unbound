# add-png-screenshots

Developer's decision 2026-09-05, saved here on his request (first in the
queue, together with `add-hud-and-menus-to-scene-viewer`): the orchestration
docs and the art critic already assume this is done.

- Every screenshot the project writes becomes a PNG: the in-game PrintScreen
  path and the scene viewer's per-`--at` shots. Both go through
  `src/unbound/app/screenshot_writer.{hpp,cpp}`, which today calls
  `SDL_SaveBMP`; the viewer names its files `<ms>.bmp` in
  `tools/scene_viewer/scene_viewer.cpp`.
- Why: agents cannot look at BMP, so every batch for the art critic is
  converted by hand with `magick` today, and the files are 4 to 8 MB each.
- There is no PNG encoder in the tree yet. `third_party/stb/` vendors
  `stb_image.h` (decoder, used by `map_compile`); `stb_image_write.h` from the
  same repository and commit is the matching single header, public domain, and
  the natural choice. Same vendoring pattern (one implementation TU, one
  `cc_library`).
- Keep the viewer's "two runs of the same script are byte-identical" property.
- On landing, the orchestrator updates the `.bmp` mentions in `STATUS.md`
  ("Scene viewer") and `PLAYTEST.md`, and the `magick` interim note in
  `docs/ORCHESTRATION.md` goes away.
