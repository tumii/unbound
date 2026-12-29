# Closing the 2D renderer can take seconds

Area: render
Where: `src/unbound/render/renderer2d_impl.cpp` `~Renderer2d` (`SDL_DestroyRenderer`), reached from `renderer.reset()` at the end of `src/unbound/app/main.cpp`; test `tests/two_process/start_errors_test.sh`, case `local_load_lines`

After five seconds of 2D local play in that test (SDL's `opengl` renderer on the `offscreen` video driver) `SDL_DestroyRenderer` blocks for 1.4 to 5.5 s, measured in four runs; the game exits only after it.
A renderer closed before a session has been drawn takes under 10 ms.
The cause is not known; frames still queued in a software OpenGL driver would fit, but nothing shows it yet, and no run on a real display and GPU has been measured.
Done when the cause is known and a quit after 2D play closes the renderer in well under a second, or when it is shown to happen only with a software driver and the code says so.
