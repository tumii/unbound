# PLAN-chat-commands-skip-cooldown: commands outside the chat flood cooldown, cooldown kept across a reconnect

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A5 (developer: "plan the cluster A fixes", one plan per cluster, split where the size forces it). A5 is split in three: this plan (cooldown), `PLAN-bot-cap-one-source.md`, `PLAN-command-executor-feedback.md`. The three touch disjoint files and can run in parallel.
Concept sources: none (no guidance CSV row covers chat rate limits).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A chat command (`/y`, `/n`, `/force …`, `/help`) is not a chat message: the developer, verbatim in ISSUE 26-11-03-17, "A command is no chat message, the flood protection is only for chat messages other players see".
Today every command waits for and lengthens the escalating chat cooldown on the client and again on the server, so a vote ballot right after a chat line is refused.
After this plan a command line neither waits for nor advances the cooldown on either side, and a player's cooldown survives a disconnect and reconnect with the same uid (ISSUE 26-10-26-02), so reconnecting no longer buys an extra line.

## Scope

- In:
  - One shared predicate `chatLineRated(raw)` (new leaf `world/chat_line_rated.hpp`) that both sides use to decide whether the cooldown judges a line.
  - Server (`GameHost`, k_chat from a joiner): a line the predicate says is not rated is routed at once, without `tryChatLine`; rated lines keep today's rule.
  - Server: the cooldown of a joiner with a non-zero uid is kept per uid on the host, so it survives the joiner's release and a reconnect; a joiner with uid 0 keeps its per-joiner cooldown.
  - Client shell (`stepShell` routing): a non-rated send issues its `ChatRequest` at once and leaves the cooldown untouched.
  - Client chat field (`app/main.cpp`): while the draft is a command line, no "(wait N s)" suffix and no grey; Enter sends a command line during a running cooldown.
- Out:
  - Any rate limit of its own for commands (the issue: "none is wanted now").
  - The host's own ego (`postLocalChat`) stays unlimited, as today.
  - Voice calls (`k_voice_call`) are not chat lines and are not touched.
  - The mute rule (`routeChatOrCommand`'s "you are muted") is unchanged; it already exempts commands.
  - Rewriting the existing tests that dodge the cooldown with a fresh host per command: the tester's job (see Test contract).

## Current state

- `src/unbound/world/chat_rate.hpp` (`:chat_rate`, std only, 78 dependents): `ChatCooldown{last_line_ns, cooldown_ns}`, `chatCooldownRemainingNs`, `tryChatLine(state, now_ns, tolerance_ns)`; base 1 s, doubling to 32 s, server tolerance `k_chat_server_tolerance_ns` 250 ms. Unchanged by this plan.
- `src/unbound/world/chat_command.hpp` (`:chat_command`, no deps, 67 dependents): `isChatCommand(text)`, true iff the text after leading ASCII whitespace starts with `/`, `\` or `!` followed by an ASCII letter.
- `src/unbound/world/chat.hpp` (`:chat`, no deps): `sanitizeChatText(raw)` drops control bytes (< 0x20, 0x7F), then truncates to `k_max_chat_text_bytes`. The server sanitizes every line before it decides command vs chat (`server/chat_commands.cpp:715`, `isChatCommand(sanitized)`; `game_host.cpp:387`, the mute check). So `isChatCommand(raw)` and the server's verdict can differ: raw `"/\x01y"` is not a command, its sanitized form `"/y"` is.
- Server, `src/unbound/server/game_host.cpp` `GameHost::poll`, `case MessageType::k_chat` (around line 1316): ignores a joiner without agent id and an empty text, then `tryChatLine(joiner->chat_cooldown, now_ns, k_chat_server_tolerance_ns)` judges every line; refused: private `chatBlockedLine(chatCooldownRemainingNs(...))` ("chat blocked, wait <n> s"); accepted: `routeChatOrCommand`. `now_ns = m_ticks_since_start * k_physics_tick_ns`. Carries `// ISSUE 26-10-26-02` and `// ISSUE 26-11-03-17` links.
- `src/unbound/server/game_host.hpp`: `Joiner::chat_cooldown` (line 914, "judged at host time"); the class Doxygen's "Chat from a joiner (k_chat)" bullet (lines 123-130) states "A joiner's cooldown lives as long as its peer slot". A joiner's uid is `joiner->identity->uid` (0 = none); bans (`m_bans`) and mutes (`m_muted_uids`) are already keyed by uid and outlive the joiner the same way (`setMuted` Doxygen).
- Client, `src/unbound/shell/shell.cpp` `route()` (around line 505): a non-empty `panel_actions.chat_send` issues a `ChatRequest` only when `tryChatLine(m_s.routing.chat_cooldown, m_in.now_ns)` accepts it, else the field stays open. Carries `// ISSUE 26-11-03-17`. Contract text in `shell/shell.hpp` `stepShell` step 2 (line 219-222). `ShellRouting::chat_cooldown` is in `shell/routing.hpp:256`.
- Client, `src/unbound/app/main.cpp` (around lines 1978-2021): `chat_wait_ns = chatCooldownRemainingNs(shell.routing.chat_cooldown, now_ns)`; while > 0 the prefix gets " (wait N s)" and `ImGuiCol_Text` is pushed as `TextDisabled`; `ImGui::InputText(...) && chat_wait_ns == 0` gates the send; `if (chat_wait_ns > 0) ImGui::PopStyleColor();` closes the push. The draft is the NUL-terminated `chat_draft` buffer.
- Local play (`session/local_session.cpp` around line 476) runs no cooldown of its own; the shell's gate is the only one. Unchanged by this plan apart from the shell gate.
- Issues closed: `docs/issues/high-26-11-03-17-commands-under-chat-cooldown.md`, `docs/issues/low-26-10-26-02-reconnect-resets-chat-cooldown.md`.

## Design

- New leaf library `//src/unbound/world:chat_line_rated` (`world/chat_line_rated.hpp`, `.cpp`), deps `:chat`, `:chat_command`. It is the single predicate both sides use (server `GameHost`, client shell and the chat field). No other module computes "is this line rated".
- Server:
  - `GameHost` gets a private `std::map<std::uint64_t, ChatCooldown> m_chat_cooldowns_by_uid;` and a private member function `ChatCooldown& chatCooldownOf(Joiner& joiner)`: the uid entry (created on first use) when `joiner.identity && joiner.identity->uid != 0`, else `joiner.chat_cooldown`.
  - k_chat: `if (chatLineRated(message.text) && !tryChatLine(chatCooldownOf(*joiner), now_ns, k_chat_server_tolerance_ns)) { blocked line; break; }` then `routeChatOrCommand` as today. A non-rated line never touches any cooldown.
  - The map is never pruned: one small entry per uid that ever sent a rated line; a lapsed entry behaves exactly like a fresh one (`tryChatLine`'s `e >= 2C` branch resets it), so keeping it changes no verdict.
  - Two live connections announcing the same uid share one cooldown (same rule as mutes).
  - Map changes and `changeMap` do not clear the map (a cooldown is about the player, not the map), matching the mute set.
- Client shell: `route()`: `else if (!chatLineRated(send) || tryChatLine(m_s.routing.chat_cooldown, m_in.now_ns))` issues the request and closes the field; the `tryChatLine` call (and so its cooldown update) runs only for a rated line.
- Chat field (`main.cpp`): before `InputText`, `bool const draft_rated = chatLineRated(<draft as string_view>)` and `chat_wait_ns = draft_rated ? chatCooldownRemainingNs(...) : 0` (drives the suffix, the push and the pop, so the push/pop pair stays balanced). After `InputText` returns true, the send gate is `!chatLineRated(<buffer>) || chatCooldownRemainingNs(shell.routing.chat_cooldown, now_ns) == 0` (the buffer after the edit, so a line whose last keystroke and Enter land in one frame is judged on what is sent).
- No wire, snapshot, replay or config change. No new keys. No new dependency edge between packages (`shell -> world`, `server -> world`, `app -> *` exist).

### Public API sketch

```cpp
// src/unbound/world/chat_line_rated.hpp  (namespace unbound)

/// \brief Whether the chat flood cooldown (world/chat_rate.hpp) judges the line `raw`: false for a
///   line the server runs as a command, true for every other line.
/// \detail Exactly `!isChatCommand(sanitizeChatText(raw))`: the server sanitizes a line before it
///   decides whether it is a command, so the client and the server must judge the sanitized text.
///   Classes:
///   - a command line ("/y", "\\help", "!force map drop", "  /n" with leading spaces): false;
///   - a line that is a command only after sanitizing (a control byte between the prefix and the
///     first letter, "/\x01y"): false;
///   - ordinary chat ("hi", "hi /map", "/ hi", "/1", "!!!", a lone "/"): true;
///   - an empty or whitespace-only text: true (callers drop empty lines before asking).
///   Pure.
[[nodiscard]] bool chatLineRated(std::string_view raw);
```

Changed contracts (Doxygen text the coder writes in place):

- `GameHost` class Doxygen, "Chat from a joiner (k_chat)" bullet, replaces today's text:
  "a line with empty text is ignored. A line `chatLineRated` (world/chat_line_rated.hpp) calls not rated (a command) is routed at once (routeChatOrCommand) and reads and changes no cooldown. A rated line is judged with tryChatLine at host time (ticks since start x k_physics_tick_ns) and k_chat_server_tolerance_ns against the sender's cooldown: one per uid for a joiner whose identity has a non-zero uid, kept by the host across the joiner's release, a reconnect and map changes, and shared by every connection announcing that uid; else the joiner's own, which lives as long as its peer slot. A refused line is neither stored, routed nor run; the joiner alone gets one private line "chat blocked, wait <n> s", n = chatCooldownRemainingNs at that host time rounded up to whole seconds, at least 1. An accepted line takes routeChatOrCommand. The host's own ego (postLocalChat) is not rate-limited."
- `stepShell` step 2 in `shell/shell.hpp`, the chat sentence becomes:
  "a non-empty chat send that `chatLineRated` calls not rated issues its ChatRequest in the field's scope and closes the field without reading or changing routing.chat_cooldown; a rated one that tryChatLine(routing.chat_cooldown, now_ns) accepts does the same; a rated one it refuses issues nothing and leaves the field open; an empty one issues nothing and closes the field".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `world/chat_line_rated.hpp` (new) | `//src/unbound/world:chat_line_rated` | 0 today |
| `server/game_host.hpp` (private member and Doxygen) | `//src/unbound/server:game_host` | 59 |
| `shell/shell.hpp` (Doxygen only) | `//src/unbound/shell:shell` | 10 |

`world/chat_rate.hpp` (78) and `world/chat_command.hpp` (67) are not edited.
Size: 9 changed files (2 new, `world/BUILD.bazel`, `server/game_host.{hpp,cpp}`, `server/BUILD.bazel`, `shell/shell.{hpp,cpp}`, `shell/BUILD.bazel`, `app/main.cpp`, `app/BUILD.bazel`, plus two issue files deleted); modules world, server, shell, app; about 40 coder turns.

### Derived data

None: no wire or snapshot field, no replay, kernel hash, config key or map changes. Checked: `ChatCooldown` is host and client state only, never serialized.

## Acceptance criteria

- `src/unbound/world/chat_line_rated.hpp` declares `chatLineRated` with the Doxygen above; `:chat_line_rated` depends on `:chat` and `:chat_command` only.
- `game_host.cpp`'s k_chat case calls `chatLineRated` and calls `tryChatLine` only for a rated line; `shell.cpp`'s route calls `chatLineRated` before `tryChatLine`; `main.cpp` computes both the wait display and the send gate through `chatLineRated`. No other file calls `isChatCommand(sanitizeChatText(...))` for a rate decision (`grep -rn "tryChatLine" src` shows only these call sites, `chat_rate.cpp` and tests).
- A joiner that sent a rated line and sends a command within the next 1 s gets the command's reply, not "chat blocked" (game_host test).
- Command lines from a joiner leave its next rated line's verdict unchanged: chat line A, then commands, then chat line B gets the verdict B would get without the commands (game_host test, see Test contract).
- A joiner with a non-zero uid that is refused, released and reconnected with the same uid within the silence is still refused ("chat blocked"); a uid-0 joiner that reconnects starts fresh (game_host test).
- The shell issues a `ChatRequest` for a command send while `routing.chat_cooldown` is in its silence, and `routing.chat_cooldown` is unchanged by it (shell test).
- `game_host.hpp`'s and `shell.hpp`'s contract text read as in "Changed contracts".
- Issue files 26-11-03-17 and 26-10-26-02 are deleted and `grep -rn "ISSUE 26-11-03-17\|ISSUE 26-10-26-02" src` is empty.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`chatLineRated` (`world/chat_line_rated_test.cc`, new):
- Each class of the Doxygen: the three prefixes followed by a letter, leading spaces, a control byte between prefix and letter (false); "hi", "hi /map", "/ hi", "/1", "!!!", "/" (true); "" and "   " (true).
- Agreement with the server: for each case, `chatLineRated(x) == !isChatCommand(sanitizeChatText(x))` (this is the contract, not an implementation copy: it pins that the client predicate is the server's).

`GameHost` (extend `server/game_host_commands_test.cc` or `game_host_test.cc`; loopback joiners as the existing chat tests build them):
- Command after chat within the silence: rated line, then `/help` (or `/y` with a vote running) one tick later: the reply arrives, no "chat blocked".
- Commands do not advance the cooldown: rated line A at t0; ten command lines; rated line B at t0 + `k_chat_base_cooldown_ns` (plus a tick, inside the window): accepted. Compare with the same timing without commands (same verdict).
- Commands do not wait: inside the silence after A a command is answered; a rated line at the same tick is refused with "chat blocked, wait <n> s".
- Reconnect, uid != 0: joiner with uid U sends A, then B inside the silence (refused); the joiner is released (timeout or kick) and a new joiner with uid U connects and sends C before A's silence ends: refused. Across a map change: same verdict.
- Reconnect, uid 0: the new joiner's first rated line is accepted.
- Two connections with the same uid share one cooldown: A from the first, B from the second inside the silence: refused.
- The tests that create a fresh host per command line only to dodge the cooldown (`game_host_commands_test.cc` comments "A fresh host per line, so the chat rate limit never interferes", lines ~202 and ~750, and any `wait_out_chat_cooldown` used only between commands) send their commands from one host. Keep a fresh host where the test needs a fresh host for another reason.

Shell (`shell/shell_test.cc`):
- Command send inside the silence: a `ChatRequest` is issued, the field closes, `routing.chat_cooldown` equals its value before the frame.
- Rated send inside the silence: nothing issued, field open (today's behaviour, keep).
- Rated send after the silence: issued, cooldown advanced (keep).

Smoke: one `GameHost` with two loopback joiners: joiner 1 calls a vote (`/vote ...` per `chat_commands.hpp`'s grammar), joiner 2 sends a chat line and then `/y` one tick later; the vote passes and joiner 2 never receives "chat blocked".

Do not test: the 1 s / 32 s / 250 ms values themselves (use `k_chat_base_cooldown_ns`, `k_chat_server_tolerance_ns` by name), the map's container type, `chatCooldownOf` (private).

## Playtest steps

`P-NET-41` (orchestrator copies it into PLAYTEST.md):
1. `./play --host` on one machine, `./play --connect <ip>` on a second (or a second instance).
2. On the joiner: type `hi`, Enter, and at once `/help`, Enter. Correct: the help lines arrive at once; the field shows no "(wait N s)" while `/help` is typed. Wrong: "chat blocked" or a greyed field for `/help`.
3. On the joiner: type `hi`, Enter, then `hi` again at once. Correct: the second is held with "(wait 1 s)" (unchanged behaviour). Over-corrected: the second `hi` goes through.
4. On the joiner: send `hi` again each time the shown wait ends, until the field shows "(wait 16 s)" (waits 1, 2, 4, 8, 16 s). Quit the client, start it again and reconnect within about 10 s, type `hi`. Correct: the server answers "chat blocked, wait <n> s". Wrong: the line goes through.

## Sequencing

1. `world/chat_line_rated.{hpp,cpp}` and its `cc_library` in `src/unbound/world/BUILD.bazel` (deps `:chat`, `:chat_command`, `visibility = ["//visibility:public"]`, next to `:chat_rate`). Builds alone.
2. Server: `game_host.hpp` (private `m_chat_cooldowns_by_uid`, `chatCooldownOf`, class Doxygen bullet, `Joiner::chat_cooldown` comment "used while the joiner has no uid"), `game_host.cpp` k_chat case, `//src/unbound/server:game_host` dep on `//src/unbound/world:chat_line_rated`. Remove both `// ISSUE` lines there.
3. Shell: `shell.cpp` route gate, `shell.hpp` step 2 text, `//src/unbound/shell:shell` dep. Remove the `// ISSUE 26-11-03-17` line.
4. App: `main.cpp` chat field (wait display from the draft, send gate after `InputText`), `//src/unbound/app:main` dep.
5. Delete `docs/issues/high-26-11-03-17-commands-under-chat-cooldown.md` and `docs/issues/low-26-10-26-02-reconnect-resets-chat-cooldown.md`; `grep -rn` both ids to confirm no link is left.

Each step builds on its own. Disjoint from `PLAN-bot-cap-one-source.md` and `PLAN-command-executor-feedback.md` except that all three are in `server/` (`game_host.*` here, `chat_commands.*` and `bot_roster.hpp` there): no shared file.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric premise; derived data listed (none).
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
