# Config loader: legacy aliases, bad-key policy, arm field

Area: config/front-end
Where: parseGameConfig (raw POST /config body, single-file migration); config: loadGameConfigNamedSet; config loadout_N_arm fields

Settle config loader and schema rough edges; done when each item below is decided and code, docs and tests agree.

- [ ] (a) The legacy monolithic `parseGameConfig` (raw `POST /config` body, old single-file migration) has no aliases for the old loadout keys; only the per-domain loader does. Add them or drop the legacy path.
- [ ] (b) `loadGameConfigNamedSet` keeps the rest of a domain when a key is unknown or bad, and drops the whole domain only for a cross-domain field. The design said "malformed keeps that domain's defaults". The developer decides which behaviour is wanted; then make code and doc agree.
- [ ] (c) Replace the `loadout_N_arm` behavior/payload field pair with a single `loadout_N_arm` config field.
