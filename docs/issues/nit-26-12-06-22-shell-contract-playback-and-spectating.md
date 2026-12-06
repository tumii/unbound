# stepShell and routing do not say what a PlaybackKey becomes or when context.spectating turns true

Area: shell
Where: `src/unbound/shell/shell.hpp` `stepShell`, `src/unbound/shell/routing.hpp` routing context

`stepShell`'s contract does not say which `PlaybackCommandKind` a `PlaybackKey` (k_slower, k_faster, ...) becomes. The routing context's `spectating` is copied from `cameras.spectating` before routing (`shell.cpp`), so it lags one frame: on the first frame of a replay a spectator key does nothing. Tests have to run a keyless frame first and take the watching setup (`bodiless_kind = k_watching`) from other tests.
Done when both headers state the mapping and the one-frame lag.
