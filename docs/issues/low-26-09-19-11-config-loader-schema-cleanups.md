# Config loader: legacy aliases, bad-key policy, arm field

Area: config/front-end
Where: parseGameConfig (raw POST /config body, single-file migration); config loadout_N_arm fields

Settle config loader and schema rough edges; done when each item below is decided and code, docs and tests agree.

- [ ] (a) The legacy monolithic `parseGameConfig` (raw `POST /config` body, old single-file migration) has no aliases for the old loadout keys; only the per-domain loader does. Add them or drop the legacy path.
- [ ] (c) Replace the `loadout_N_arm` behavior/payload field pair with a single `loadout_N_arm` config field.
