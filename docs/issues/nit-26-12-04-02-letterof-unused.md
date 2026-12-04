# Shell keys: letterOf has no production caller left

Area: presentation (shell input)
Where: `src/unbound/shell/keys.hpp` (`letterOf`), `src/unbound/shell/keys_test.cc`

The voice menu reads keys through `voiceMenuKeyOf` (grid position, digits, Y/N); `letterOf` is now used only by `keys_test.cc` and as a helper inside other tests. Dead public API in a header 20+ targets include.

Done when `letterOf` is removed together with its tests, or a production caller needs it again and the link goes.
