# PLAN-admin-password-config: the server config's admin_password reaches GameHost

Status: ready
Pair: low
Backlog source: docs/backlog/command-line-interface.md lines "/admin <password> => if correct, server now takes force commands from you" and "server config gets an admin password field, defaults to \"admiNunbound\"" (plan 2 of 7)
Concept sources: none beyond the draft (guidance/unbound - menus.csv names admin rights as a server concept only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: PLAN-command-grammar landed (`GameHost::setAdminPassword`, the `/admin <password>` login).

## Goal

A server owner sets the admin password in the server config (file, in-game settings menu, browser panel); a listen host and a dedicated server hand it to `GameHost`, so `/admin <password>` works on every hosted server out of the box with the draft's default "admiNunbound".

## Scope

- In: config key `admin_password` (server domain, string, default "admiNunbound", advanced row, help text); `ServeSettings::admin_password`; both hosted sessions call `GameHost::setAdminPassword`; the three `ServeSettings` construction sites pass `config.admin_password`.
- Out: hiding or masking the value in the editors (it shows as plain text, like every string field); a hashed password; local play (it has no admins; its ego is always host).

## Current state

- `src/unbound/config/game_config.hpp` struct `GameConfig`, block "-- Serving (listen-server AND the dedicated `--serve` runnable) --" (line ~281): `server_name`, `max_players`, `server_clamp`, ...
- `src/unbound/config/game_config_fields.cpp`: `k_advanced_keys` (`std::array<std::string_view, 54>`, line ~284, `upnp` and `net_port` in it), the help table (`{"upnp", "..."}, {"server_clamp", "..."}` around line 409), the descriptor rows of `ConfigSection::k_server` ending `upnp`, `server_clamp` (line ~611).
- `src/unbound/config/game_config_fields.hpp` `FieldDescriptor::advanced` comment: "Exactly these 54 keys, no others: …" (lists them).
- Tests that bind this: `config/game_config_test.cc` `ServerRowsAfterTheTwelfthAreAdvancedAndEndWithServerClamp`, the 54-key advanced set test (line ~1160), `EveryServerRowHasAOneLineHelpText`; `config/default_config_files_test` (every descriptor key in `configs/default.<domain>.cfg`).
- `src/unbound/app/config_menu.cpp` `fieldAppliesLive`: of the server keys only `respawn_delay_s` and `spawn_reservation_distance_m` are live, so `admin_password` reads "restart to apply" in the menu with no code change.
- `src/unbound/session/hosting.hpp` `ServeSettings{server_name, map_name, max_players, slice_view_allowed, replay}`; built positionally at `app/server_main.cpp:94`, `app/main.cpp:694` (dedicated `--serve` from the client binary) and `app/main.cpp:935` (listen host).
- `session/host_session.cpp:141` and `session/dedicated_server.cpp:84` call `host.setSliceViewAllowed(serve_settings.slice_view_allowed)`.

## Design

- `GameConfig::admin_password` (`std::string`, default `"admiNunbound"`), declared after `server_clamp` in the serving block, with a one-line comment: the password `/admin` checks; empty turns the login off.
- Descriptor `{"admin_password", ConfigSection::k_server, StringField{&GameConfig::admin_password}}` inserted directly before the `server_clamp` row (so `server_clamp` stays the last server row). Advanced: add `"admin_password"` to `k_advanced_keys` (55 entries) and to the comment list in `game_config_fields.hpp` ("Exactly these 55 keys"). Help: "Password for /admin <password> in chat; empty turns admin login off."
- `configs/default.server.cfg`: `admin_password = admiNunbound` on the line before `server_clamp = none`. The other `*.server.cfg` files stay as they are (a missing key keeps the default).
- `ServeSettings::admin_password` (`std::string`, last member, so existing positional initialisers stay valid), Doxygen: "The password `/admin` checks (GameConfig::admin_password); handed to GameHost::setAdminPassword."
- `host_session.cpp` and `dedicated_server.cpp`: `host.setAdminPassword(serve_settings.admin_password);` next to `setSliceViewAllowed`.
- The three construction sites append `config.admin_password` after the replay settings argument.
- Numbers: the default "admiNunbound" is the draft's. No new dependency edge (app -> session, session -> server exist).

### Public API sketch

```cpp
// src/unbound/session/hosting.hpp
struct ServeSettings {
    // ... existing members ...
    /// The password `/admin` checks (GameConfig::admin_password); handed to
    /// GameHost::setAdminPassword. Empty turns the login off.
    std::string admin_password;
};

// src/unbound/config/game_config.hpp, GameConfig serving block
// The password `/admin <password>` in chat checks on a hosted server; empty turns the login off.
std::string admin_password = "admiNunbound";
```

`runHostThread` and `runDedicatedServer` Doxygen gain: "`serve_settings.admin_password` goes to GameHost::setAdminPassword before the first poll."

### Blast radius

| changed header | target | rdeps (of 1570) |
|---|---|---|
| config/game_config.hpp, game_config_fields.hpp | //src/unbound/config:config | 97 |
| session/hosting.hpp | //src/unbound/session:hosting | 15 |

`config:config` is the widest header here (97 dependents), so its edit is step 1 alone. Changed files: 9 (`game_config.hpp`, `game_config_fields.hpp`, `game_config_fields.cpp`, `configs/default.server.cfg`, `hosting.hpp`, `host_session.cpp`, `dedicated_server.cpp`, `app/main.cpp`, `app/server_main.cpp`); modules config, session, app; every edit is one to three lines. About 25 coder turns.

### Derived data

`configs/default.server.cfg` gains the key (in scope). The advanced-key count goes 54 -> 55 in code and comment. Nothing else (no wire, snapshot or map change).

## Acceptance criteria

1. `fieldDescriptors()` has a `k_server` row `admin_password` (StringField, advanced, non-empty one-line help) directly before `server_clamp`; `server_clamp` is still the last server row.
2. A default-constructed `GameConfig` has `admin_password == "admiNunbound"`; parsing `configs/default.server.cfg` gives the same; a file line `admin_password =` (empty value) parses to an empty password.
3. `FieldDescriptor::advanced`'s comment names exactly the keys `k_advanced_keys` holds (55).
4. (Playtest P-CFG-45 and the code read: both sessions call `setAdminPassword(serve_settings.admin_password)`.) A listen host or dedicated server started from a config with `admin_password = s3cret` accepts `/admin s3cret` from a joiner and refuses `/admin admiNunbound` ("wrong admin password"); with `admin_password =` it answers "admin login is off".
5. `bazel test //...` and `//:smoke` pass; `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- Config: the new row's section, kind, advanced flag, help presence, position before `server_clamp`; default value; round-trip through serialize and parse (including the empty value); the advanced set equals the doc's 55 keys (the existing test's expected set gains `admin_password`); `default.server.cfg` lists it (existing test).
- Session: one test per hosted path is enough if a seam exists; otherwise the GameHost-level behaviour is already covered by PLAN-command-grammar and acceptance 4 is a playtest. Do not start a real UDP server in a unit test.
- Do not test: the default password's spelling outside the config default test.

## Playtest steps

`P-CFG-45` Settings menu, server tab, advanced options on: `admin_password` shows "admiNunbound" and "restart to apply". Set it to `test1`, host (`./play --host`), join from a second client: `/admin admiNunbound` answers "wrong admin password", `/admin test1` makes everyone see "<name> is admin". Clear the field, re-host: `/admin test1` answers "admin login is off".

## Sequencing

1. Config: member, descriptor row, `k_advanced_keys`, help entry, the header comment, `configs/default.server.cfg`. Migrate the existing config tests' expected advanced set if it is a literal (one line; following the API change). Builds and tests green alone.
2. `ServeSettings::admin_password`; `setAdminPassword` calls in both sessions; the three app construction sites. Builds alone.

Not parallel with PLAN-chat-history-completion (both edit `app/main.cpp`, different regions; the orchestrator may still run them in parallel and merge by hand).

## Out of scope / follow-ups

- Masking the field in both editors (a `secret` flag on `FieldDescriptor`) and keeping it out of `GET /schema` defaults: follow-up if the developer wants it.
- The other plans of the draft: see PLAN-command-grammar "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch members documented.
- [x] The default comes from the draft; the 55-key count recomputed from `k_advanced_keys` (54 today).
- [x] Current state cited from code read at 082fd9f (config fields, tests, ServeSettings sites, session setters).
- [x] No probe needed; derived data: the default cfg line and the advanced count.
- [x] P-CFG-45 free; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled; the 97-dependent config header is step 1 alone; 9 files of one to three lines each, 3 modules (kept as one plan: neither half does anything alone).
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
