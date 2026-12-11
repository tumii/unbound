# PLAN-server-hardening-c: no public admin password, and a dedicated server that exits cleanly on a fatal exception

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (§3 developer decisions, S8 admin password; area "timing" items #21 part b and #25) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md. The developer's standing rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth; the truth is with the server; remotes are NOT rewound and never shown in the past."
Concept sources: none (server administration; no guidance row covers it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part c of three. Independent of parts a and b (`PLAN-server-hardening-a.md`, `PLAN-server-hardening-b.md`): the files are disjoint, so it can run in parallel with either.

## Goal

Every shipped server config carries the same admin password, "admiNunbound", so anyone who has read the repo or played a test is admin on every server: they can kick, ban and change maps. After this plan no config ships a password. A hosted session whose `admin_password` is empty makes up a random one at start and prints it to the operator, and the literal value `off` turns admin login off.

Separately, an exception that escapes the dedicated server's loop today calls `std::terminate`. That drops every player with no word, and the open replay is left unsaved. After this plan the server prints the reason, saves the recording and exits non-zero.

## Scope

- In:
  - `GameConfig::admin_password` defaults to empty. The three tracked server configs (`configs/{default,ftdm,rabbit}.server.cfg`, the ones the zip and the tests ship) set `admin_password =` (empty).
  - `resolveAdminPassword(configured, seed)`:
    - `off` gives admin login off (an empty password for `GameHost`);
    - empty gives a random 12-character password from an unambiguous alphabet;
    - anything else is used as is.
  - Both hosting sessions (the dedicated `runDedicatedServer` and the listen host `runHostThread`) resolve the configured value at start, hand the result to `GameHost::setAdminPassword` and print one line right after the hosting banner:
    - a generated password is printed in full;
    - a configured one is never echoed;
    - `off` prints "admin login is off".
  - The config field's tooltip and the code comments describe the new meaning of empty and `off`.
  - `runDedicatedServer` returns `int`. It catches `std::exception` around one loop iteration (poll, tick, record, commands). On a catch it:
    - prints `[serve] fatal: <what>`;
    - stops an active recording (saving its file) and prints `[serve] saved <name>`;
    - writes the profile capture as on a normal stop;
    - returns 1.
  - A normal stop returns 0. `server_main.cpp` and `main.cpp`'s `--serve` path return that value.
- Out (non-goals and follow-ups):
  - No migration of old user configs. A user config with the old password keeps it as a configured password; playtesters get fresh configs.
  - `configs/tester.server.cfg` and `configs/tumi.server.cfg`: personal configs, ignored by `.gitignore:98` (`configs/*.cfg`, with only `default.*`, `rabbit.server.cfg` and `ftdm.server.cfg` re-included). They do not exist in a coder's worktree and are not committed; the developer edits his local copies by hand.
  - Surviving a throw inside `GameServer::tick` (a half-stepped world): not attempted; the clean exit is the decided behaviour.
  - A top-level catch for the listen host's thread (`runHostThread`): not requested.
  - Showing the generated password in the game's UI (chat line, settings menu): not requested; it goes to stdout.
  - `chat_commands.hpp`'s rule "empty `admin_password` in the context: admin login is off" stays. Resolution happens before `GameHost` sees the value.
  - The per-joiner send guard: part a.

## Current state

Cited on main at 89bfe67.

- `src/unbound/config/game_config.hpp:308-310`: `std::string admin_password = "admiNunbound";`, with a comment saying empty turns the login off.
- `src/unbound/config/game_config_fields.cpp:406`: tooltip "Password for /admin <password> in chat; empty turns admin login off."; the field row is at `:616`.
- `configs/{default,ftdm,rabbit}.server.cfg:30`: `admin_password = admiNunbound`. These three are the tracked server configs (`configs/BUILD.bazel:7-15` `default_cfgs`; `dist/*layout_test.py` ship the same set). The developer's local `tester.server.cfg` and `tumi.server.cfg` carry the same line but are gitignored.
- `src/unbound/config/default_config_files_test.cc:272-314` checks the shipped presets (`ShippedServerPresetTest`, instantiated at `:313-314` with default, rabbit, ftdm) list every server key once, in order, and parse cleanly. `game_config_test.cc:3644-3676` covers the row, round trips and an empty value. Nothing pins the old default.
- `src/unbound/session/hosting.hpp`:
  - `ServeSettings::admin_password` (`:27-29`, documented "Empty turns the login off");
  - `printHostingBanner` (`:31-41`), implemented in `hosting.cpp`;
  - target `//src/unbound/session:hosting` (deps `platform:socket`, `platform:socket_types`, `replay:settings`, `common:game_version`); no test target today.
- `src/unbound/session/dedicated_server.cpp`:
  - `:57-60` banner, `:62-65` the "[serve] '<name>' on udp/<port> ..." line, `:97` `host.setAdminPassword(serve_settings.admin_password)`;
  - `:108` forces `replay_settings.ring = false`, so the server records only to a file; `:109` the `replay::RecordingSession replay`;
  - the loop is `:171-235`: poll `:181`, tick `:185`, `replay.serverTick` `:189`, commands `:192-195`, with no try;
  - `:236` prints "[serve] stopping", `:237-243` writes the profile capture; the function returns `void`.
  - Its header doc `dedicated_server.hpp:29-86` (`:63` the admin password sentence) declares it at `:87-91`.
- `src/unbound/session/host_session.cpp:109-112` banner, `:146` `host.setAdminPassword(serve_settings.admin_password)`; header doc `host_session.hpp:47`.
- Callers: `src/unbound/app/server_main.cpp:107-117` (`return 0;` after) and `src/unbound/app/main.cpp:842-853` (`return 0;` after).
- `src/unbound/replay/recording_session.hpp:94-96`: `RecordingSession::stop()` closes the open file and returns its name (nullopt when not recording). `status().recording` says whether a file is open (`dedicated_server.cpp:117`). The destructor only closes the file and does not count it as a save (`:66`).
- `src/unbound/server/chat_commands.cpp:565`: an empty `context.admin_password` answers "admin login is off".
- `docs/status/network.md` line 24 documents `default "admiNunbound"`. PLAYTEST `P-CFG-45` tests that default.

## Design

Modules: `config` (default and tooltip), `session` (`hosting`, `dedicated_server`, `host_session`), `app` (two call sites). Data: the three tracked `configs/*.server.cfg`. No new dependency edge. `hosting` gains a test target.

### Admin password

`hosting.{hpp,cpp}` gains `AdminLogin`, `ResolvedAdminPassword`, `resolveAdminPassword`, `adminPasswordLine` and the constants below:
- Generation: `std::mt19937_64 rng(seed)`; each of the 12 characters is `k_admin_password_alphabet[rng() % k_admin_password_alphabet.size()]`.
- The alphabet is `23456789abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ`: digits without 0 and 1, lowercase without l, uppercase without I and O. That is 57 characters, so about 70 bits in 12 characters, and nothing in it splits a chat argument.
- The seed comes from the caller: `(std::uint64_t{std::random_device{}()} << 32) ^ std::random_device{}()` in both sessions. `hosting.cpp` stays free of `random_device` so the function is testable.

In `runDedicatedServer`, right after the "[serve] '<name>' on udp/..." line:

```cpp
ResolvedAdminPassword const admin = resolveAdminPassword(serve_settings.admin_password, seed);
std::printf("[serve] %s\n", adminPasswordLine(admin).c_str());
```

`host.setAdminPassword(admin.password)` replaces `:97`. `runHostThread` does the same right after `printHostingBanner` (`:109-112`) with the prefix `[net] `, and `:146` takes `admin.password`.

Config text:
- `game_config.hpp`: "The password `/admin <password>` in chat checks on a hosted server. Empty (the default): the hosting session generates a random one at start and prints it. `off`: admin login is off."
- Tooltip: "Password for /admin <password> in chat; empty: a random one is made at start and printed; off: no admin login."
- `ServeSettings::admin_password`: "The configured password (GameConfig::admin_password), resolved by resolveAdminPassword at session start; the result goes to GameHost::setAdminPassword."
- The `dedicated_server.hpp:63` and `host_session.hpp:47` sentences: "`resolveAdminPassword(serve_settings.admin_password, <random seed>)` goes to GameHost::setAdminPassword before the first poll, and `adminPasswordLine` of it is printed right after the hosting banner (prefix "[serve] " / "[net] ")."

### Fatal exit

- `runDedicatedServer` returns `int` (`[[nodiscard]]`).
- The body of the `while` loop, from the `--profile-seconds` check to the command loop, is wrapped in `try { ... } catch (std::exception const& e) { fatal = e.what(); break; }`, with a `std::optional<std::string> fatal` declared before the loop. Pacing and the tick-load meter stay outside the try.
- After the loop:
  - when `fatal`: print `[serve] fatal: <what>`, and when `replay.status().recording`, `if (auto const saved = replay.stop()) std::printf("[serve] saved %s\n", saved->c_str());`;
  - otherwise print `[serve] stopping`, as today.
  - The profile capture is written in both cases.
  - Return `fatal ? 1 : 0`.
- `server_main.cpp` returns `unbound::runDedicatedServer(...)`. `main.cpp`'s `--serve` branch does the same.
- The header doc gains: "Returns 0 after platform::stopRequested() or `capture.seconds`. An std::exception escaping one loop iteration (poll, tick, record or commands) ends the loop: "[serve] fatal: <what>" is printed, an active recording is stopped and saved ("[serve] saved <name>"), the profile capture is written as on a normal stop, and 1 is returned. Anything that is not an std::exception still terminates."

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_admin_login_off` | `"off"` | developer decision (keep a literal value meaning off) | `session/hosting.hpp` |
| `k_generated_admin_password_length` | 12 | developer decision (S8) | `session/hosting.hpp` |
| `k_admin_password_alphabet` | 57 characters above | engineering choice: no look-alikes, no whitespace | `session/hosting.hpp` |
| fatal exit code | 1 | engineering choice (any non-zero; the binaries' other failures return 1) | `dedicated_server.cpp` |

### Public API sketch

`src/unbound/session/hosting.hpp`:

```cpp
/// \brief The configured admin_password value that turns admin login off (exact, case-sensitive).
inline constexpr std::string_view k_admin_login_off = "off";

/// \brief Length of a generated admin password.
inline constexpr std::size_t k_generated_admin_password_length = 12;

/// \brief The characters a generated admin password is drawn from: no 0, 1, l, I or O, no
///   whitespace.
inline constexpr std::string_view k_admin_password_alphabet =
    "23456789abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ";

/// \brief Where a hosted session's admin password came from.
enum class AdminLogin : std::uint8_t {
    k_configured,  ///< the config named a password
    k_generated,   ///< the config left it empty; one was made at start
    k_off,         ///< the config said k_admin_login_off
};

/// \brief A hosted session's admin password and its origin.
struct ResolvedAdminPassword {
    /// \brief What GameHost::setAdminPassword gets; empty exactly when login is off.
    std::string password;
    AdminLogin login = AdminLogin::k_configured;
};

/// \brief The admin password a hosted session uses for the configured value `configured`.
/// \detail
///   - `configured == k_admin_login_off`: {"", k_off}.
///   - `configured` empty: {a password of k_generated_admin_password_length characters, each
///     k_admin_password_alphabet[rng() % its size] for a std::mt19937_64 seeded with `seed`,
///     k_generated}. The same seed gives the same password.
///   - anything else ("OFF", " off" and "offline" included): {configured, k_configured}.
///   Pure.
[[nodiscard]] ResolvedAdminPassword resolveAdminPassword(std::string_view configured,
                                                         std::uint64_t seed);

/// \brief The start-up line a hosting session prints about its admin login, without prefix.
/// \detail k_generated: "admin password: <password> (generated; set admin_password in the
///   server config to choose one, or off)". k_configured: "admin password: set in the server
///   config" (the password itself is never printed). k_off: "admin login is off". Pure.
[[nodiscard]] std::string adminPasswordLine(ResolvedAdminPassword const& resolved);
```

`src/unbound/session/dedicated_server.hpp`:

```cpp
/// \brief ... (existing text, with the admin sentence and the return contract above)
[[nodiscard]] int runDedicatedServer(GameMap const* map, ServeSettings serve_settings,
                                     std::uint16_t port, MovementConstraint session_constraint,
                                     ModeRules mode_rules, std::int32_t ctf_overtime_min,
                                     double respawn_delay_s, double spawn_reservation_distance_m,
                                     int bots, int bot_team, bool upnp_enabled,
                                     ServeProfile const& capture = {});
```

### Blast radius

- `src/unbound/config/game_config.hpp` (`//src/unbound/config:config`): 121 rdeps. The edit is a default value and its comment, in a commit of its own (step 1), together with the field tooltip and the three cfg files.
- `src/unbound/session/hosting.hpp` (`//src/unbound/session:hosting`): 15 rdeps.
- `src/unbound/session/dedicated_server.hpp` (`//src/unbound/session:dedicated_server`): 11 rdeps.
- `src/unbound/session/host_session.hpp` (`//src/unbound/session:host_session`): 9 rdeps, doc only.
- Size: 12 source files:
  - `game_config.hpp`, `game_config_fields.cpp`;
  - `hosting.{hpp,cpp}`, `dedicated_server.{hpp,cpp}`, `host_session.{hpp,cpp}`, `session/BUILD.bazel`;
  - `server_main.cpp`, `main.cpp`.
- Plus three one-line cfg edits and tests: new `hosting_test.cc`, `default_config_files_test.cc`, `game_config_test.cc`.
- Three modules. About 30-50 coder turns.

### Derived data

None. No wire, kernel, snapshot, replay or map change. The settings menu reads the field table, so its server tab shows an empty `admin_password` row with the new tooltip without further change.

## Acceptance criteria

- `GameConfig{}.admin_password` is empty.
- Each of `configs/{default,ftdm,rabbit}.server.cfg` parses to an empty `admin_password`.
- No tracked file under `configs/` or `src/` contains "admiNunbound" (`git grep admiNunbound -- configs src` is empty).
- `resolveAdminPassword`:
  - `off` gives an empty password and `k_off`;
  - empty gives a 12-character password from the alphabet and `k_generated`;
  - any other value is returned unchanged with `k_configured`.
- `adminPasswordLine` contains the password exactly for `k_generated` and never contains a configured password.
- `runDedicatedServer` and `runHostThread` pass the resolved password to `GameHost::setAdminPassword` and print `adminPasswordLine` right after the hosting banner (dedicated: right after the "[serve] '<name>' on udp/..." line), prefixed "[serve] " and "[net] ".
- `runDedicatedServer` returns `int`. A `std::exception` from poll, tick, record or commands ends it with the documented lines and 1, and a normal stop returns 0. Both binaries return that value.
- No comment or tooltip still says that an empty `admin_password` turns admin login off (except `chat_commands.hpp`'s context field, which describes `GameHost`'s resolved value).

## Test contract

- `resolveAdminPassword` (new `src/unbound/session/hosting_test.cc`, new `cc_test :hosting_test` with `:hosting`):
  - `"off"` gives {"" , k_off}.
  - `""` with a few seeds: `k_generated`, length `k_generated_admin_password_length`, every character in `k_admin_password_alphabet`; seeds 1 and 2 give different passwords.
  - `"s3cret"`, `"OFF"`, `" off"`, `"offline"` give themselves with `k_configured`.
- `adminPasswordLine`: `k_generated` contains the password; `k_configured` does not contain the configured password; `k_off` equals "admin login is off".
- Config (`default_config_files_test.cc`): a new `TEST_P(ShippedServerPresetTest, ShipsNoAdminPassword)` asserts `admin_password` parses empty for each instantiated preset (default, rabbit, ftdm). Never read `tester` or `tumi`: they are not in the runfiles. In `game_config_test.cc`, `GameConfig{}.admin_password` is empty. The existing round-trip and empty-value tests stay.
- `runDedicatedServer`'s fatal path: no unit test (it owns a real socket and runs until a signal); the reviewer checks it against the criteria.
- Do not test: the exact generated string for a seed; the alphabet's contents beyond membership; any stdout capture.

## Playtest steps

- P-CFG-61 Admin password. Fresh checkout: `./play --serve` with the shipped `default.server.cfg`.
  - The console shows "[serve] admin password: <12 characters> (generated; ...)" right after the hosting lines. A second client joins: `/admin` with those 12 characters makes everyone see "<name> is admin". `/admin admiNunbound` answers "wrong admin password".
  - Restart the server: a different password is printed.
  - Set `admin_password = test1` in the server cfg and restart: the console says "admin password: set in the server config" and does not show `test1`; `/admin test1` works.
  - Set `admin_password = off`: the console says "admin login is off"; `/admin off` answers "admin login is off".
  - Repeat the first two checks once with `./play --host` from a terminal (the line is prefixed "[net] ").
  - In the settings menu (server tab, advanced options on), `admin_password` is empty and its tooltip names the generated password and `off`.
  - Wrong: any server accepts "admiNunbound" from a shipped config; a configured password appears in the console; the same generated password twice in a row.

Supersedes P-CFG-45.

## Sequencing

1. `config/game_config.hpp` default and comment, `game_config_fields.cpp` tooltip, the three tracked `configs/*.server.cfg` lines (one commit; the shared header's own step).
2. `session/hosting.{hpp,cpp}`: constants, `AdminLogin`, `ResolvedAdminPassword`, `resolveAdminPassword`, `adminPasswordLine`; `:hosting_test` target in `session/BUILD.bazel`.
3. `session/dedicated_server.cpp` and `session/host_session.cpp`: resolve, print, set; their header doc sentences.
4. `session/dedicated_server.{hpp,cpp}`: `int` return, the loop catch, the fatal epilogue; `app/server_main.cpp` and `app/main.cpp` return it.

Steps 1 and 2 are independent. Can run in parallel with parts a and b (disjoint files). Other queued plans do not touch these files. `main.cpp` is shared with many plans, but the edit is a one-line return at `:842`.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; derived data listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist (P-CFG-61: highest used is P-CFG-60); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
