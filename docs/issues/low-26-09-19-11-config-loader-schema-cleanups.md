# Config loader: legacy aliases, bad-key policy, arm field

Area: config/front-end
Where: parseGameConfig (raw POST /config body, single-file migration); config loadout_N_arm fields

Settle config loader and schema rough edges; done when each item below is decided and code, docs and tests agree.

- [ ] (a) The legacy monolithic `parseGameConfig` (raw `POST /config` body, old single-file migration) has no aliases for the old loadout keys; only the per-domain loader does. Add them or drop the legacy path. Decided: drop the legacy monolithic raw-POST `parseGameConfig` path, provided no live client uses it. Finding (open question for the developer, not a decision): the condition does not hold, so the path is not dropped yet: a live client uses it: the browser config page's Save (`save()` in `serve/config_page/config_page.html`) posts the merged blob to `POST /config` after writing `active.cfg`, and that handler's read-only 409 checks are pinned by about ten `config_server_test` cases. Dropping it means first moving the page's Save onto the per-domain `POST /configs/<domain>/<name>` writes (as `saveDomainsUnder` already does for read-only domains) and porting those tests; `parseGameConfig` itself stays either way: other `config_server` handlers and many tests call it.
