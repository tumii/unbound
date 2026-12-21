# PLAN-map-editor-origin: the configure panel answers only its own pages

Status: ready
Branch: feature/map-editor
Pair: normal
Backlog source: none; ISSUE 26-12-21-20 (`docs/issues/high-26-12-21-20-configure-panel-accepts-any-origin.md`), filed on this branch
Concept sources: none (tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runway piece 2d. Runs after `PLAN-map-editor-page` (2b): both edit `config_server.hpp`. It can run beside 2c and 3. The branch does not merge into `main` without it.

## Goal

While the configure panel runs, a web page from anywhere else can start the game, write config files and start a bake; with DNS rebinding it can also read and overwrite map sources. After this plan the panel refuses every request that does not come from its own pages or from a plain local client.

## Scope

- In:
  - One check in `ConfigServer::servePanel`, before dispatch, on the `Host` and `Origin` headers of every request, whatever its method and target.
  - The rule as a pure function in a leaf of its own.
  - The contract text in `config_server.hpp` and `map_editor_api.hpp`. ISSUE 26-12-21-20 is closed: its file and the comment above `servePanel` are deleted.
- Out:
  - A login, a token or TLS; `Access-Control-*` headers; frame headers (`X-Frame-Options`); `Sec-Fetch-*` checks.
  - Protection from programs on the same machine: they can send any header.
  - The other parsing in `readRequest` (`Content-Length`, the caps).

## Current state

- `src/unbound/serve/config_server.cpp`:
  - `struct Request { method, target, body }`. `readRequest(fd, Request*)` reads the header block up to `\r\n\r\n` and the body, and keeps no header but the request line.
  - `servePanel` reads the request, then dispatches in one `if / else if` chain. Two branches are special: `POST /start` with `quit` returns from the loop, and `/editor/` goes to `MapEditorApi`.
  - The listen socket is IPv4 loopback only.
- `app/main.cpp` prints and opens `http://127.0.0.1:<port>/`.
- The pages (`config_page.html`, the info page, the editor) set no referrer policy and use no sandboxed iframe and no `<form>`. Both iframes are same-origin.
- `serve/http_test_client.cpp` sends `Host: 127.0.0.1` without a port and no `Origin`. It is the only other HTTP client of the panel in the repo.
- `map_editor_api.hpp`, class detail, paragraph "Other origins", describes the hole.

## Design

### The rule

A request is the panel's own when both hold:

1. **Host.** There is exactly one `Host` header, and its host part is `127.0.0.1` or `localhost`, in any case. A `:<digits>` port may follow and is not compared. Page names re-pointed at 127.0.0.1 fail here: the browser sends the page's own name as `Host`.
2. **Origin.** There is no `Origin` header, or exactly one whose value is `http://` followed by the `Host` value, compared without case. So `http://127.0.0.1:9999` does not pass for `Host: 127.0.0.1:7788`, and neither does `null`.

Reasons:

- Browsers send `Origin` with every cross-origin `POST` and `PUT`, so rule 2 covers every request that changes something. A cross-origin `GET` may come without one. No `GET` of the panel writes a config, starts a program or touches a map, and without an `Access-Control-*` header the other page cannot read the answer.
- `Origin` is compared with `Host`, not with the bound port. The panel then keeps working through a forwarded port (`ssh -L 9000:localhost:<port>`), and the function needs no port.
- `[::1]` is refused: the socket is IPv4.

A refused request gets `403 Forbidden`, `text/plain`, body `request from another page refused\n`, and nothing else happens. The check runs directly after `readRequest`, before any dispatch, so `quit` and `/editor/` are behind it too. A refused save's body has been read by then and is dropped; its size cap is unchanged. `on_request` still runs once per connection.

### Files

- New `src/unbound/serve/request_guard.hpp`, `request_guard.cpp`, target `:request_guard`: no dependencies, default visibility.
- `config_server.cpp`: `Request` gains `std::string headers`, filled by `readRequest` with the lines after the request line, up to but without the blank line, each ending in `\r\n`. `servePanel` calls the guard. Dep `:request_guard` in `:serve`.
- `config_server.hpp`: the paragraph "Deliberately simple: binds the LOOPBACK interface only" gains the rule and the 403 answer.
- `map_editor_api.hpp`: the "Other origins" paragraph becomes: no answer carries an `Access-Control-*` header and `OPTIONS` is 405. This class checks neither `Host` nor `Origin`; its caller must refuse foreign requests first, as `ConfigServer::servePanel` does (`isOwnPanelRequest`).

### Public API sketch

```cpp
// serve/request_guard.hpp
/// \brief True when an HTTP request to the panel comes from one of its own pages or from a local
///   client that is no browser page.
/// \detail `headers` holds the header lines after the request line, each ending in "\r\n", without
///   the blank line that ends them. Names are matched without case; spaces and tabs around a value
///   are ignored. True when both hold:
///   - Exactly one `Host` header, whose value is `127.0.0.1` or `localhost` (any case), optionally
///     followed by `:` and one or more digits. The port is not compared with anything.
///   - No `Origin` header, or exactly one whose value equals "http://" + the Host value (any case),
///     port included. "null" and an empty value do not pass.
///   A page of another site fails the second rule on every POST and PUT; a page whose name is
///   re-pointed at 127.0.0.1 (DNS rebinding) fails the first one. A cross-origin GET without an
///   Origin passes: the caller must not change anything on a GET. Pure.
[[nodiscard]] bool isOwnPanelRequest(std::string_view headers);
```

### Blast radius

- `config_server.hpp` (`//src/unbound/serve:serve`): 15 targets in `rdeps`, itself included. `map_editor_api.hpp`: comment only.
- Files: 2 new, 4 changed (`config_server.hpp/.cpp`, `map_editor_api.hpp`, `serve/BUILD.bazel`), the issue file deleted, plus the tester's. One module. About 30 coder turns.

### Derived data

None.

## Acceptance criteria

1. `servePanel` calls `isOwnPanelRequest` exactly once, directly after `readRequest` succeeds and before the first dispatch branch.
2. A refused request reaches neither `launch`, `map_editor_api.handle` nor any file write.
3. `request_guard.hpp` includes no first-party header.
4. `config_server.hpp` states the rule and the 403; `map_editor_api.hpp` no longer describes the hole.
5. `grep -rn "26-12-21-20" src docs/issues` finds nothing.
6. No answer carries an `Access-Control-*` header.
7. `scripts/dependency-graph.sh --check` and `scripts/unused_deps.py --check` pass.

## Test contract

New target `//src/unbound/serve:request_guard_test` for the function; the panel cases go into `config_server_test` and `map_editor_api_test`. `httpRequest` in `http_test_client` gets what the tester needs to send its own `Host` and `Origin`; its present callers keep compiling and passing.

- `isOwnPanelRequest`, Host: `127.0.0.1`, `localhost` and `LOCALHOST`, each with and without a port, pass. Refused: no Host, two Host headers, an empty value, another name, `127.0.0.1.example.com`, `localhost.example.com`, `127.0.0.1:` without digits, `127.0.0.1:80x`, `[::1]`, `user@127.0.0.1`.
- Header form: other headers before and after; the name in another case; spaces and a tab around the value; a header whose name only ends in `host` (`X-Forwarded-Host`) counts neither as a Host nor as a second one.
- Origin: absent passes; equal to `http://` plus the Host value passes, with and without a port. Refused: another port, a port on one side only, `https://` with the same host, `localhost` against `127.0.0.1`, `null`, an empty value, another site, two Origin headers, a trailing `/`.
- Through `servePanel`: with a foreign `Origin`, and again with a foreign `Host`, each of `POST /start` (`local` and `quit`), a config save, `PUT /editor/api/maps/<n>` and `POST /editor/api/bake/<n>` answers 403; `launch` is not called, the config and map files are unchanged, `GET /editor/api/bake` still says idle, and the panel still serves. `GET /` and `GET /editor/api/maps/<n>` with a foreign `Host` answer 403.
- Smoke: with `Host: 127.0.0.1:<port>` and `Origin: http://127.0.0.1:<port>`, a config save, a map save and `POST /start` with `local` work as before.
- Not to test: the 403's wording, programs that forge headers.

## Playtest steps

- P-CFG-91 The panel in real browsers (`./play --configure`; once in Firefox, once in Chromium, at the printed `http://127.0.0.1:<port>/`, then at `http://localhost:<port>/`): save a config under a new name, start a local game, quit the panel with its quit button. Correct: every action works at both addresses. Wrong: a status text `request from another page refused`.

It supersedes no step.

## Sequencing

1. `request_guard` and its target.
2. `Request::headers` in `readRequest`, the check in `servePanel`, the dep.
3. The two header comments; delete the issue file and its comment.

Conflicts with any plan that edits `serve/config_server.*`; 2b must be merged first.

## Open questions

None.

## Ready checklist (planner)

- [x] The API sketch has `\brief` and `\detail`; it has no precondition.
- [x] No tuned numbers.
- [x] "Current state" cited from the branch's code at a092ad35d. That browsers send `Origin` on cross-origin POST and PUT, and on same-origin ones as scheme, host and port, is the Fetch standard's rule; measured for Chromium 158 in `probes/map-editor-dom-2/` (BASE 43c622676): same-origin POST (with and without a body) and PUT carry `http://` + Host at `127.0.0.1` and `localhost`, a cross-origin POST carries the other page's origin, a same-origin GET carries none. Cross-origin PUT and Firefox were not measured; P-CFG-91 covers the panel's own pages in Firefox.
- [x] No geometric premise; derived data none.
- [x] P-CFG-91 is in the runway's range.
- [x] No new module edge.
- [x] Blast radius filled in.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
