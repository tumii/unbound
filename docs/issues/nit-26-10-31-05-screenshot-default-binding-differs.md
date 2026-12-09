# Screenshot key: the shipped config binds P, the compiled default and KEYS do not

Area: config
Where: `configs/default.input.cfg` (`bind_screenshot`), `src/unbound/config/game_config.hpp` (`bind_screenshot`), `docs/KEYS.md` Screenshot row

`configs/default.input.cfg` has `bind_screenshot = PrintScreen, P`; the compiled default and KEYS have PrintScreen only. How the two combine at runtime is unchecked.

Done when the config, the compiled default and KEYS agree.

Decided: add P as the secondary binding in the compiled default and in KEYS.md.
