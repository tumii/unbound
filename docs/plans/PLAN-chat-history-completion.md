# PLAN-chat-history-completion: Up/Down sent-line history and Tab completion in the chat field

Status: ready
Pair: normal
Backlog source: docs/backlog/command-line-interface.md lines "enable sent-history, … local buffer size: 32 messages. Pressing down traverses the history in the other direction up until the last unsent (potentially empty) message" and "enable tab-completion: if the typed word is a unique substring of a named variable (see below), tab completes the word. if there are multiple, tab rotates through all matches until it is back to just the written letters" (plan 3 of 7)
Concept sources: none (no guidance row covers the chat field's editing keys).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: PLAN-command-grammar landed (`src/unbound/world/command_grammar.hpp`: `k_command_words`, `k_command_preambles`, `k_command_lists`, `findCommandWord`, `commandModeNames`).

## Goal

The chat field behaves like a console: Up and Down walk the last 32 lines this client sent, and Tab completes the word being typed from what the command at that position takes (command words, maps, modes, players, list names).
It makes the command line from PLAN-command-grammar practical to type during a match.

## Scope

- In:
  - `ui/chat_history.hpp/.cpp`: a pure history of sent lines (capacity 32, draft kept while browsing).
  - `ui/chat_completion.hpp/.cpp`: pure candidate selection over the grammar table and Tab cycling.
  - `app/main.cpp`: the chat `InputText` gets `ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_CallbackCompletion` and a callback over the two pure modules; the map list comes from the client's own catalogue (developer decision), modes from `commandModeNames()`, players from the session roster.
  - `shell/frame_assembly`: the Tab scoreboard does not show while the chat field is open (Tab is the completion key there).
- Out: persisting history across app runs; completing inside a word (completion works on the last word of the line); completing setting names (PLAN-rule-settings-chat adds them); a server-sent map list (developer decision: the client's own catalogue).

## Current state

- `src/unbound/app/main.cpp`: `std::array<char, unbound::k_max_chat_text_bytes + 1> chat_draft{}` (line ~1006); the chat window (line ~1560-1640) draws `ImGui::InputText("##chat_input", chat_draft.data(), chat_draft.size(), ImGuiInputTextFlags_EnterReturnsTrue)`; on Enter with no local cooldown wait it sets `next_panel_actions.chat_send` to the draft and clears it. The `ClearChatDraft` panel command (emitted by the shell on `OpenChat` and `CloseChat`, `shell/shell.cpp:376-381`) clears the draft (main.cpp ~1393). An empty send closes the field (`shell.cpp:476-482`). `view->roster` is `std::vector<AgentIdentity>` (`shell/session_datums.hpp` `SessionView::roster`; `AgentIdentity::name`).
- Key routing: while `routing.chat_input_open`, every key down/up and text event is consumed by `RouteConsumer::k_chat_field` and still reaches ImGui (`shell/routing.cpp:139-145`), so Up, Down and Tab reach the `InputText` and no gameplay binding.
- Scoreboard: `shell/frame_assembly.cpp:504` `overlays.show_scoreboard = k_key_tab < in.held_keys.size() && in.held_keys[k_key_tab]` reads the held-key array directly, so today Tab in the chat field shows the scoreboard. `AssemblyContext` (`frame_assembly.hpp:113`) is filled in `shell.cpp:714ff`.
- ImGui 1.92.8 (`MODULE.bazel`): `ImGuiInputTextFlags_CallbackHistory` fires on Up/Down and takes key ownership of both arrows while active; `ImGuiInputTextFlags_CallbackCompletion` fires on Tab through `Shortcut(ImGuiKey_Tab, 0, id)` (`imgui_widgets.cpp:4922-4926, 5313-5325`). `ImGuiInputTextCallbackData::DeleteChars(0, BufTextLen)` sets the cursor to 0; `InsertChars(0, text)` moves it past the insert and truncates at `BufSize - 1` for a non-resizable buffer (`imgui_widgets.cpp:4355-4392`). Keyboard navigation is not enabled (no `NavEnableKeyboard` in `src/`), so Tab is not a focus key.
- `world/map_catalog.hpp` `discoverMapCatalog(dir)` (reads the filesystem once; `listed` excludes `maps/internal_maps.txt`); `platform/paths.hpp` `resolveRuntimePath("maps")` is what the sessions pass it.
- `world/chat_command.hpp` `isChatCommand`, `matchMapNames` (exact ASCII-case-insensitive match wins, else every name containing the needle, input order).

## Design

- New targets in `src/unbound/ui/BUILD.bazel`: `:chat_history` (no deps beyond the standard library) and `:chat_completion` (deps `//src/unbound/world:chat`, `//src/unbound/world:chat_command`, `//src/unbound/world:command_grammar`). ui -> world is an allowed edge.
- `app/main.cpp` owns, next to `chat_draft`: `unbound::ui::ChatHistory chat_history;`, `std::optional<unbound::ui::CompletionCycle> chat_completion;`, the map list `std::vector<std::string> const completion_maps = unbound::discoverMapCatalog(unbound::platform::resolveRuntimePath("maps")).listed;` and `std::vector<std::string> const completion_modes = unbound::commandModeNames();` (both once, before the frame loop). Per frame, while the field is open, `completion_players` = each non-empty `AgentIdentity::name` of `*view->roster` once, in roster order.
- The callback (a free function in main.cpp's anonymous namespace, `UserData` a small struct of pointers to the four objects above) handles:
  - `EventFlag == CallbackHistory`: `EventKey == ImGuiKey_UpArrow` -> `historyOlder`, `ImGuiKey_DownArrow` -> `historyNewer`, with the buffer's current text; any Up/Down also clears `chat_completion`.
  - `EventFlag == CallbackCompletion`: `completeChatLine(current text, lists, chat_completion)`.
  - When the returned text differs from the buffer: `DeleteChars(0, BufTextLen)`, `InsertChars(0, text)`, then `CursorPos = SelectionStart = SelectionEnd = BufTextLen`.
- On a non-empty `chat_send`: `recordSentLine(chat_history, line)`. On `ClearChatDraft`: `endBrowsing(chat_history)` and `chat_completion.reset()`.
- `AssemblyContext::chat_input_open` (bool, default false), set in `shell.cpp` from `m_s.routing.chat_input_open`; `show_scoreboard` becomes Tab held and not `context.chat_input_open`. The scoreboard in the spawn column (`scoreboard_over_lower`) is unaffected.
- Numbers: capacity 32 (draft); completion results are bounded by `k_max_chat_text_bytes` (128, `world/chat.hpp`), the draft buffer's size minus its terminator.
- KEYS.md gains Up/Down/Tab in the chat paragraph (orchestrator, at landing).

### Public API sketch

`src/unbound/ui/chat_history.hpp`:

```cpp
/// \brief How many sent lines the chat field remembers.
inline constexpr std::size_t k_chat_history_capacity = 32;

/// \brief The lines this client sent from its chat field, oldest first, and the Up/Down
///   browsing position.
struct ChatHistory {
    std::vector<std::string> sent;        ///< oldest first, at most k_chat_history_capacity
    std::optional<std::size_t> browsing;  ///< index into `sent` the field shows; unset: editing
    std::string draft;                    ///< the field's text when browsing began
};

/// \brief Records `line` as the newest sent line and ends browsing.
/// \detail An empty `line` is not recorded (browsing still ends). Any other line is appended, also
///   when it equals the newest one; beyond k_chat_history_capacity the oldest line is dropped.
void recordSentLine(ChatHistory& history, std::string_view line);

/// \brief Up: the text the field shows after the key, given its text `current` now.
/// \detail `sent` empty: `current`, nothing changes. Not browsing: `draft = current`, browsing
///   becomes the newest index, that line is returned. Browsing at index i > 0: i - 1 (the line
///   sent before). At index 0: stays there and returns sent[0]. A recalled line edited in the
///   field is not stored: leaving it and coming back shows the line as sent.
[[nodiscard]] std::string historyOlder(ChatHistory& history, std::string_view current);

/// \brief Down: the text the field shows after the key, given its text `current` now.
/// \detail Not browsing: `current`, nothing changes. Browsing at i below the newest index: i + 1.
///   At the newest index: browsing ends and `draft` is returned (the unsent line, possibly empty).
[[nodiscard]] std::string historyNewer(ChatHistory& history, std::string_view current);

/// \brief Ends browsing; `sent` and its order are kept (the field was opened or closed).
void endBrowsing(ChatHistory& history);
```

`src/unbound/ui/chat_completion.hpp`:

```cpp
/// \brief The values completion offers per argument kind.
struct CompletionLists {
    std::span<std::string const> maps;     ///< the client's listed maps
    std::span<std::string const> modes;    ///< commandModeNames()
    std::span<std::string const> players;  ///< the roster's names, each once
};

/// \brief A running Tab cycle through several matches.
struct CompletionCycle {
    std::string left;                  ///< the line the last Tab produced
    std::string before;                ///< the line up to the completed word (prefix char included)
    std::string typed;                 ///< the word as typed before the first Tab
    std::vector<std::string> matches;  ///< in candidate order, at least two
    std::size_t shown = 0;             ///< the match `left` shows; matches.size() = `typed` shown
};

/// \brief The candidates for the last word of `line`, by the command grammar.
/// \detail Words are split on ASCII whitespace; the last word is the text after the last
///   whitespace character (empty when `line` is empty or ends in whitespace). When
///   isChatCommand(line):
///   - the last word is the first word: every k_command_words name with `listed`, in table
///     order, then k_command_preambles;
///   - the first word (prefix character dropped, lower-cased) is "vote" or "force" and the last
///     word is the second: every listed row that is votable (after vote) or forcible (after
///     force), in table order;
///   - otherwise let W be the command word (the first word, or the second after a preamble),
///     R = findCommandWord(W lower-cased) and i the index of the last word among W's arguments
///     (0 for the word right after W). No R: none. The kind is R's preamble_args[i] after a
///     preamble, else bare_args[i] (i >= 2: k_none), except that once an argument of kind
///     k_player has begun, every later word is k_player too. k_map: lists.maps; k_mode:
///     lists.modes; k_player: lists.players; k_list_name: k_command_lists; k_list_filter: when
///     matchMapNames(k_command_lists, previous word) has exactly one entry, that list's items
///     (commands: the listed row names; maps: lists.maps; modes: lists.modes; players:
///     lists.players; preambles: k_command_preambles), else none; k_none: none.
///   A line that is not a command: lists.players. Pure.
[[nodiscard]] std::vector<std::string> completionCandidates(std::string_view line,
                                                            CompletionLists const& lists);

/// \brief One Tab on `line`: the line the field shows next.
/// \detail When `cycle` is set and cycle->left equals `line`, the cycle advances: shown + 1
///   modulo matches.size() + 1; the result is before + matches[shown], or before + typed when
///   shown == matches.size(); `left` becomes the result. Otherwise any cycle is cleared and the
///   last word W is completed (for the first word of a command line, W without its prefix
///   character, which the result keeps): with M = matchMapNames(completionCandidates(line,
///   lists), W): W empty or M empty: `line` unchanged. M of one: W replaced by M[0], no cycle.
///   M of several: W replaced by M[0] and `cycle` = {result, the line up to W, W, M, 0}. A
///   result longer than k_max_chat_text_bytes is never returned: `line` comes back unchanged and
///   `cycle` is cleared. Pure apart from `cycle`.
[[nodiscard]] std::string completeChatLine(std::string_view line, CompletionLists const& lists,
                                           std::optional<CompletionCycle>& cycle);
```

`src/unbound/shell/frame_assembly.hpp`: `AssemblyContext::chat_input_open` ("the chat field is open: Tab completes there and shows no scoreboard"); `assembleFrame`'s doc: "the scoreboard rows … while Tab is held at the pump and context.chat_input_open is false, or …" (replacing "show_scoreboard stays Tab-only" with "show_scoreboard is Tab held with the chat field closed").

### Blast radius

| changed header | target | rdeps (of 1570) |
|---|---|---|
| ui/chat_history.hpp, ui/chat_completion.hpp (new) | //src/unbound/ui:chat_history, :chat_completion | 0 today |
| shell/frame_assembly.hpp | //src/unbound/shell:frame_assembly | 11 |

Changed files: 8 (4 new in ui, `ui/BUILD.bazel`, `app/main.cpp` + `app/BUILD.bazel`, `shell/frame_assembly.hpp/.cpp`, `shell/shell.cpp`); modules ui, app, shell. About 60-80 coder turns.

### Derived data

None.

## Acceptance criteria

1. `ChatHistory` keeps at most 32 lines; Up from editing shows the newest sent line, repeated Up walks back to the oldest and stays there, Down walks forward and past the newest restores the unsent draft (also an empty one).
2. `completionCandidates` follows the position rules for every row of `k_command_words` (bare and after each preamble) and for the five list names; a plain chat line offers player names.
3. `completeChatLine`: a unique substring completes; several matches cycle in candidate order, then the typed word, then the first match again; any edit between two Tabs starts a new completion; the prefix character of a command word is kept.
4. In the running client the chat field's Up/Down/Tab do the above (P-HUD-51), and Tab with the field open shows no scoreboard (`assembleFrame` test with `chat_input_open`).
5. Sent lines (chat and commands) enter the history; a line held back by the local cooldown does not (it was not sent).
6. `bazel test //...`, `//:smoke`, the unused-deps and dependency-graph checks pass.

## Test contract

- `recordSentLine`: empty line (not recorded, browsing ends); 31, 32 and 33 lines (the oldest dropped at 33); a duplicate of the newest (recorded).
- `historyOlder` / `historyNewer`: empty history; one line; several; Up past the oldest; Down while editing; Down past the newest returns the exact draft (empty and non-empty); `endBrowsing` then Up starts from the newest again with the new draft.
- `completionCandidates`: empty line; "/" alone; first word ("/m", "!m", "\\m"); after `/vote ` and `/force ` (assert against the rows' flags, not a literal list); `/map ` arg 0 (maps) and `/map x ` arg 1 (modes); `/mode ` arg 0 (modes) and arg 1 (maps); `/kick ` and `/kick two words ` (players for every word); `/force admin ` (players) vs `/admin ` (none: bare_args); `/list ` (list names), `/list maps ` (maps), `/list pla ` (players, unique list match), `/list s ` (ambiguous list: none); an unknown command word; a third argument of map (none); a plain chat line (players).
- `completeChatLine`: no match (unchanged, no cycle); unique (replaced, prefix kept, no cycle); exact match among substrings (the exact one, per matchMapNames); several (first, second, …, typed, first again: the full cycle over three matches); an edit between Tabs (the cycle restarts from the new word); trailing whitespace (unchanged); a completion that would exceed 128 bytes (unchanged); case-insensitive matching with the candidate's own spelling in the result.
- `assembleFrame`: Tab held with `chat_input_open` false shows the scoreboard, with it true does not; the spawn-column scoreboard is unaffected.
- Smoke: none beyond the playtest; the ImGui callback is wiring.
- Do not test: the capacity value itself (test the drop relation at capacity + 1 using `k_chat_history_capacity`), the map list contents.

## Playtest steps

`P-HUD-51` Local play (`./play`), 720p and 1080p window:
1. Open chat (Y), send "hello", "/list maps", "/help". Open chat, Up three times: "/help", "/list maps", "hello"; Up again stays on "hello"; Down twice: "/help"; Down again: the empty field.
2. Type "abc", Up, Down: "abc" is back.
3. Type "/ma" Tab: "/map". Type " " then part of a map name shared by several maps (e.g. "_t") and press Tab repeatedly: it cycles through each matching map, then back to "_t", then the first again.
4. Type "/force k" Tab: "/force kick". Type " " and the first two letters of your own player name, Tab: your name completes (do not send).
5. While pressing Tab in the open field no scoreboard appears; with the field closed Tab shows it.
Wrong: Up/Down move the cursor or do nothing; the scoreboard flashes on Tab; the cycle skips the typed word; a completion drops the leading "/".

## Sequencing

1. `ui/chat_history.hpp/.cpp` + BUILD target. Builds alone.
2. `ui/chat_completion.hpp/.cpp` + BUILD target. Builds alone.
3. `AssemblyContext::chat_input_open`, the `show_scoreboard` gate and its doc, `shell.cpp` sets it. Builds alone.
4. `app/main.cpp` wiring (state, lists, callback, record on send, reset on `ClearChatDraft`) and `app/BUILD.bazel` deps (`//src/unbound/ui:chat_history`, `:chat_completion`, `//src/unbound/world:map_catalog`, `//src/unbound/world:command_grammar` if not already reachable).

Can run beside PLAN-kickban-mute and PLAN-rule-settings-core/-apply (disjoint files). Shares `app/main.cpp` with PLAN-admin-password-config (different regions).

## Out of scope / follow-ups

- Setting names as completion candidates arrive with PLAN-rule-settings-chat (it extends `completionCandidates` for words after a preamble and the host's bare first word).
- Persisting history to disk; completion inside the line; a server-sent map list for maps the client lacks.
- The other plans of the draft: see PLAN-command-grammar "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; preconditions: none real (all total).
- [x] Numbers: 32 (draft), 128 (`k_max_chat_text_bytes`).
- [x] Current state cited from code read at 082fd9f and from the ImGui 1.92.8 source (`imgui_widgets.cpp` lines named).
- [x] No probe needed; derived data: none.
- [x] P-HUD-51 free; no "with tests" in coder steps.
- [x] ui -> world is allowed; app -> * is allowed; no cycle.
- [x] Blast radius filled; 8 files, 3 modules.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every In line (720p and 1080p only in the playtest: the field's layout does not change).
- [x] Open questions empty.
