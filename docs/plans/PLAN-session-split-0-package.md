# PLAN-session-split-0-package: the `//src/unbound/session` package, with `SessionViewBuilder` and `RoundLedger` as its first targets

Status: done (merged; kept only for its Series section, which the later plans of the session-split series cite; deleted with the series' last plan)

## Series

The session code in `src/unbound/app` is one Bazel target `:session` (`session.cpp`, 3586 lines; `session.hpp`, 538; `session_feed.cpp`, 558; `session_view.cpp`, 186; `session_test.cc`, 2662). It changed in 70 commits from 2026-10-15 to 2026-11-05, against main.cpp's 97 in the same span. Every netcode, rules, replay or kill-cam plan loads it whole. The series moves it, in pieces, into a new SDL- and ImGui-free package `//src/unbound/session` that never depends on `app`. Each later plan creates its new files directly in the package, so `app/session.cpp` shrinks plan by plan instead of moving in one go.

Developer decisions (2026-11-05):
- **Home:** a new package `//src/unbound/session`, not more targets in `app`.
- **Depth:** plans 0 to 6 are pure moves (moved text and evaluation order kept, test files changed only by `git mv` and include or dep lines). Plan 7 turns the joining client's message dispatch into a state datum plus a function with its own tests.
- **Order:** the fix of high issue 26-11-05-01 (the joined client's input lead, `runClientThread`) is planned and merged before plan 1. This plan 0 touches one include line of `session.cpp` and may run before, after or alongside that fix.

| # | Plan | Content |
|---|---|---|
| 0 | session-split-0-package (this) | Package, structural assertion, `session_view` and `round_ledger` moved; include hygiene of the targets that need no session code. |
| 1 | session-split-1-feed-sounds | `session_feed`, `sound_feed`, `voice_feed`, `mine_sound_edges` moved; the sound and hit helpers of `session.cpp` (`SoundDiffer`, `lookAheadExplosions`, `heldInputForEgo`, `isLocalConfirmedHit`, `produceAuthoritativeSounds`, `pushAuthoritativeFeedback`, `publishHitConfirmation`, `pushMineSoundCues`) into `session/session_sounds`. |
| 2 | session-split-2-world-commands | `spawnBots`/`makeWorld`/`resolveBotTeam` into `session/session_world`; the host executor (`executeHostCommand` and its roster helpers, `session.cpp` l.616-877) and the local executor (the `execute_local_command` lambda) into `session/session_commands`; `runDedicatedServer` and `host_port_mapping` into the package. |
| 3 | session-split-3-request-intake | One request-intake helper replaces each role's "read, skip id 0 and the last seen id" blocks (about 8 kinds per role). |
| 4 | session-split-4-local | `runPhysicsThread` (737 lines) into `session/local_session`, with `local_death`, `local_respawn`. |
| 5 | session-split-5-host | `LiveSpool`/`publishLiveOrSpooled` into `session/live_spool`; `runHostThread` (410 lines) into `session/host_session`. |
| 6 | session-split-6-client-move | `runClientThread` (1153 lines) into `session/client_session`; `replay_thread` moved; `app/session.{hpp,cpp}` deleted. |
| 7 | session-split-7-client-receive | The client's message dispatch (18 `case`s) as a joiner state datum plus a receive function, unit-tested. |

Plans 1 to 7 are written after this one lands; their split may still change. Where a later plan moves a file that `app` code outside the session also uses (`live_profile`, `step_timing_scopes`, `sound_feed`), it moves the file into the package and `app` depends on the package (`app -> *` allows that).

