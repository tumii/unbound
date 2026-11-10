# PLAN-vote-hud: vote and ready panel, VY / VN / VR in the voice menu

Status: ready (start only after PLAN-poll-session and PLAN-hud-layout have landed on `main`)
Pair: normal
Backlog source: docs/backlog/update-hud.md ("voting: add hud path -> in vgs menu": "pop it open for an active question/vote", "add stats (2 for, 2 against, 5 not voted -> as single bar (left green, right red, central gray, comparted with vertical lines per player ...))", "key-combos vy/vn vote yes/no;", "also add vr for readying up/unreadying", "(those 2 additional V-menu options are only available during vote/warmup)")
Concept sources: guidance/unbound - gameplay.csv row "voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system""; guidance/unbound - menus.csv has no vote row. No deviation or under-playtest file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A running vote and the warmup's ready count are visible without reading chat, and a player answers with two keys: V Y, V N, V R.
Votes fail today mostly because players do not notice them or will not type; a panel with a tally bar and a two-key answer removes both obstacles.

## Scope

- In:
  - A passive poll panel at the voice-menu element's place: the vote (question, one divided tally bar, counts, time left, key hint) or, without a vote, the warmup's ready standing (one bar per counted team, own state, key hint). It takes no input.
  - Voice-menu root entries Y "Vote yes", N "Vote no" (only while a vote runs) and R "Ready" / "Unready" (only in warmup while the player may ready up).
  - The shell issues a `PollActionRequest` for them.
  - Scene viewer `--poll vote|ready` for the reviewer and art-critic.
- Out:
  - The V menu's gate is unchanged (developer decision): it opens only with a live body; players without one keep `/y`, `/n`, `/ready`. The panel itself shows for everyone, with the chat commands as its hint when the menu cannot open.
  - No new HUD element type or hud-file token: the panel uses the `voice_menu` element's rect and is hidden with it.
  - Calling a vote from the menu, vote history, per-player ballots.
  - Local play, replays, the tutorial: no poll state, so nothing shows.

## Current state

- After PLAN-poll-session: `SessionView::poll` (`PollView {PollState state; received_at_ns}`; `VotePoll {question, yes, no, eligible, needed, own, idle_remaining_ms}`, `ReadyPoll {rows {team_id, humans, ready}, own_ready, own_counts}`), `PollActionRequest`, `ShellRequests::poll`, `issue`.
- `src/unbound/ui/voice_menu.hpp` / `.cpp`: `k_voice_menu` (5 nodes; a node's children are a consecutive range; leaves carry a `VoiceCall`), `stepVoiceMenu(at, letter)` -> `VoiceMenuMiss | VoiceMenuDescend | VoiceMenuSay`, `voiceMenuNodeAt`, `voiceMenuPath`, `voiceChatText`, `voiceMenuView(at)` -> `VoiceMenuView {title, rows {letter, label}}`.
- `src/unbound/shell/routing.hpp`: `RoutingState::voice_menu` / `voice_menu_keys`, the `k_voice_menu` and `k_voice_menu_open` handlers (Doxygen lines 391-425), `voiceMenuAllowed` (line 381), `SayVoiceLine` in `ShellCommand`; `RouteContext` (line 264). `shell/shell.cpp` turns `SayVoiceLine` into `issue(…, VoiceRequest{0, call})` (line 447) and fills `FrameLabels::voice_menu` (line 798).
- `src/unbound/app/shell_panels.hpp` `drawVoiceMenu(view, rect)`; `app/main.cpp` line 1613 draws it in `voiceMenuElement(layout)`'s rect when that element is enabled; `tools/scene_viewer/scene_viewer.cpp` line 956 does the same for `--voice-menu`.
- After PLAN-hud-layout the shipped `voice_menu` element is `anchor=bottom-left offset=52,-136 size=240,120`: above the status box, right of the left speed bar.
- `shell/keys.hpp` `ShellBindings::voice_menu` (`ResolvedKey`) names the menu key; `docs/KEYS.md` line 57 describes the menu.

## Design

Modules: `ui` (menu tree, new leaf `poll_panel`), `shell` (routing, shell), `app` (drawing, main), `tools/scene_viewer`. New edges: `ui:voice_menu` and `ui:poll_panel` -> `//unbound/game:poll_state`; `ui:poll_panel` -> `world:team_palette` (team names). Main thread only.

### Menu

- `VoiceMenuNode` gains `std::optional<PollAction> action`; a leaf has exactly one of `call` and `action`.
- New tree (8 nodes): 0 root 'V' "Voice" children 1..5; 1 'G' "Global" child 6; 2 'V' "Vicinity" child 7; 3 'Y' "Vote yes" `k_vote_yes`; 4 'N' "Vote no" `k_vote_no`; 5 'R' "Ready" `k_toggle_ready`; 6 'S' "Shazbot" global; 7 'S' "Shazbot" vicinity.
- `VoiceMenuAvailability {bool vote; bool ready; bool own_ready}` from the poll state: `vote` = a vote runs; `ready` = `state.ready` set and `own_counts`; `own_ready` copied.
- An action leaf that is not available does not exist for stepping or viewing: its letter is a miss (closes the menu, the key goes on, as any unknown key) and its row is not listed. R's label is "Unready" when `own_ready`.
- Routing: `VoiceMenuAct` gives the new command `SendPollAction{action}`, closes the menu and captures the key exactly as `VoiceMenuSay` does. The shell issues `PollActionRequest{0, action}`. `RouteContext` gains `ui::VoiceMenuAvailability voice_availability`, filled from `in.session->poll.state` each frame.

### Panel

- `ui/poll_panel.hpp` builds a `PollPanelView` from the poll state; `app/shell_panels` draws it; `main.cpp` draws it in the `voice_menu` element's rect when that element is enabled, the menu is closed (the open menu takes the place) and the view exists. No app-mode gate: spectators and the dead see it too.
- A vote wins over ready when both are present.
- Bars: one cell per head. Vote: `eligible` cells, `yes` filled from the left in the good colour, `no` from the right in the bad colour, the rest grey, a marker line after the first `needed` cells from the left. Ready: per row `humans` cells, `ready` filled from the left, marker after `humans / 2 + 1` cells (the strict majority of `readyPassed`).
- Colours: `k_banner_good_color` / `k_banner_bad_color` (`render/visuals.hpp`) for yes and no, the bar track grey of the weapon rows (`IM_COL32(40,40,40,200)`) for open cells, 1 px dividers between cells drawn only when a cell is at least 4 px wide, the marker a 2 px white line over the bar's height plus 2 px each side.
- Time left: `ceil(max(0, idle_remaining_ms - (now_ns - received_at_ns) / 1e6) / 1000)` seconds.
- Hint: when `menu_reachable` (the frame's `voiceMenuAllowed` holds), the menu key's name then the letter; otherwise the chat commands.
- Layout in the 240x120 rect at the HUD caption font (13 px): title row, question row (clipped to the width), bar (12 px, `k_hud_row_bar_h_px`), counts row with the time right-aligned, hint row. Ready: title row, then per team a label row with its bar, hint row; rows that would pass the rect's bottom are not drawn.

### Scene viewer

`--poll vote` stages `VotePoll{"map drop (ctf)", 2, 2, 9, 5, k_none, 21000}` at age 0, `--poll ready` stages two rows (CORE 1 of 3, DEEP 2 of 2), not ready, counting; both draw the panel in the `--hud` layout's voice-menu element with `menu_reachable` true and key name "V". Any other value: parse error "unknown --poll '<v>'" (exit 2). With `--voice-menu` the menu takes the place and its rows follow the staged availability.

### Public API sketch

```cpp
// src/unbound/ui/voice_menu.hpp

struct VoiceMenuNode {
    char letter = 'V';
    std::string_view label;
    std::optional<VoiceCall> call;
    /// A leaf that acts on the poll instead of saying a line; never set together with `call`.
    std::optional<PollAction> action;
    VoiceMenuNodeId first_child = 0;
    std::uint8_t child_count = 0;
};

/// \brief The tree: root 'V' "Voice" -> 'G' "Global" -> 'S' "Shazbot" {k_shazbot, k_all,
///   k_radio}; root -> 'V' "Vicinity" -> 'S' "Shazbot" {k_shazbot, k_nearby, k_positional};
///   root -> 'Y' "Vote yes" {k_vote_yes}; root -> 'N' "Vote no" {k_vote_no}; root -> 'R'
///   "Ready" {k_toggle_ready}.
/// \detail Invariants: node 0 is the root; every other node is the child of exactly one node;
///   child ranges lie inside the array; sibling letters are distinct and in 'A'..'Z'; a leaf
///   has exactly one of `call` and `action`, every other node neither; no two leaves say the
///   same VoiceCall or carry the same PollAction.
inline constexpr std::array<VoiceMenuNode, 8> k_voice_menu;

/// \brief Which poll entries the menu offers now.
struct VoiceMenuAvailability {
    bool vote = false;       ///< Y and N exist
    bool ready = false;      ///< R exists
    bool own_ready = false;  ///< R reads "Unready"
    bool operator==(VoiceMenuAvailability const&) const = default;
};

/// \brief The availability `state` gives: vote = state.vote is set; ready = state.ready is
///   set and its own_counts; own_ready = state.ready is set and its own_ready. Pure.
[[nodiscard]] VoiceMenuAvailability voiceMenuAvailability(PollState const& state);

/// \brief What a letter does at an open node: act on the poll (the menu closes).
struct VoiceMenuAct {
    PollAction action;
};
using VoiceMenuStep = std::variant<VoiceMenuMiss, VoiceMenuDescend, VoiceMenuSay, VoiceMenuAct>;

/// \brief The step `letter` takes from the open node `at`.
/// \pre at < k_voice_menu.size() and k_voice_menu[at] is not a leaf.
/// \detail The child of `at` whose letter equals `letter` exactly (uppercase): a non-leaf
///   child gives VoiceMenuDescend{child}, a call leaf VoiceMenuSay{its call}, an action leaf
///   VoiceMenuAct{its action} when available (k_vote_yes and k_vote_no need
///   `available.vote`, k_toggle_ready needs `available.ready`) and VoiceMenuMiss when not. No
///   such child gives VoiceMenuMiss. Pure.
[[nodiscard]] VoiceMenuStep stepVoiceMenu(VoiceMenuNodeId at, char letter,
                                          VoiceMenuAvailability available);

/// \brief The view of the open node `at`: title as before; rows = its children in tree order
///   without the action leaves that are not available; the k_toggle_ready row's label is
///   "Unready" when `available.own_ready`, else the node's label.
/// \pre As stepVoiceMenu.
[[nodiscard]] VoiceMenuView voiceMenuView(VoiceMenuNodeId at, VoiceMenuAvailability available);
```

`voiceMenuNodeAt`, `voiceMenuPath` and `voiceChatText` keep their contracts (`voiceMenuNodeAt` walks with every action available; a path ending on any leaf is nullopt).

```cpp
// src/unbound/ui/poll_panel.hpp   (target //src/unbound/ui:poll_panel)

/// \brief One tally bar: `cells` heads, `left` filled from the left, `right` from the right,
///   a marker after `marker` cells from the left. left + right <= cells; marker <= cells.
struct PollBar {
    std::string label;  ///< empty for the vote; the team's display name for ready
    std::uint8_t cells = 0;
    std::uint8_t left = 0;
    std::uint8_t right = 0;
    std::uint8_t marker = 0;
    bool operator==(PollBar const&) const = default;
};

/// \brief What the poll panel shows.
struct PollPanelView {
    std::string title;     ///< "VOTE" or "READY"
    std::string question;  ///< the vote's question; empty for ready
    std::vector<PollBar> bars;
    std::string counts;    ///< vote: "<yes> yes  <no> no  <open> open"; ready: empty
    std::string time;      ///< vote: "<n> s"; ready: empty
    std::string own;       ///< "you: yes" / "you: no" / "you: ready" / "you: not ready" / ""
    std::string hint;
    bool operator==(PollPanelView const&) const = default;
};

/// \brief The panel for `state` aged `age_ns`, or nullopt when it holds neither a vote nor a
///   ready standing.
/// \pre age_ns >= 0.
/// \detail A vote wins when both are set.
///   Vote: title "VOTE"; question; one bar {"", eligible, min(yes, eligible), min(no,
///   eligible - left), min(needed, eligible)}; counts with open = eligible - left - right;
///   time = ceil(max(0, idle_remaining_ms - age_ns / 1e6) / 1000) then " s"; own "you: yes" /
///   "you: no" for a ballot, "" for none; hint "<key> Y yes   <key> N no" when
///   `menu_reachable`, else "/y yes   /n no".
///   Ready: title "READY"; one bar per row in order {teamDisplayName(team_id), humans,
///   ready, 0, humans / 2 + 1}; own "you: ready" / "you: not ready" when own_counts, else "";
///   hint, only when own_counts: "<key> R unready" or "<key> R ready" by own_ready when
///   `menu_reachable`, else "/ready"; without own_counts the hint is empty.
///   <key> is `menu_key_name` verbatim. Pure.
[[nodiscard]] std::optional<PollPanelView> pollPanelView(PollState const& state,
                                                         std::int64_t age_ns,
                                                         bool menu_reachable,
                                                         std::string_view menu_key_name);
```

```cpp
// src/unbound/shell/routing.hpp
/// \brief The voice menu chose a poll action: the shell issues PollActionRequest{0, action}.
struct SendPollAction {
    PollAction action;
};
// ShellCommand gains SendPollAction. RouteContext gains:
    /// The poll entries the voice menu offers this frame (ui::voiceMenuAvailability of the
    /// session's poll state).
    ui::VoiceMenuAvailability voice_availability;
```

The `k_voice_menu` handler's Doxygen gains: "... into VoiceMenuAct gives SendPollAction{action}, closes the menu, adds the key and ends" and names `context.voice_availability` as what `stepVoiceMenu` is called with. `FrameLabels` (`shell/shell.hpp`) gains `std::optional<ui::PollPanelView> poll_panel` ("pollPanelView of the session's poll at `FrameInputs::now_ns`, with voiceMenuAllowed and the voice-menu binding's display name; nullopt while the voice menu is open"); `voice_menu` is now `voiceMenuView(node, availability)`.

```cpp
// src/unbound/app/shell_panels.hpp
/// \brief Draws the poll panel as one input-transparent ImGui window over `rect` (logical UI
///   px): the HUD panel background, then title, question, each bar with its label, counts and
///   time on one row (time right-aligned), `own`, and the hint; rows below rect's bottom are
///   not drawn. Bars as in the plan's Design (cells, dividers from 4 px cell width, marker).
void drawPollPanel(ui::PollPanelView const& view, render::HudRect rect);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `ui/voice_menu.hpp` | `//src/unbound/ui:voice_menu` | 53 |
| `shell/routing.hpp` | `//src/unbound/shell:routing` | 18 |
| `ui/poll_panel.hpp` (new) | new leaf | shell, app, scene_viewer |

No tree-wide header. `voice_menu.hpp`'s signature change (two functions gain a parameter) breaks its callers until they pass the availability: steps 1 and 2 land together or step 1 keeps defaulted parameters; this plan takes the second form (default `VoiceMenuAvailability{}`), so each step builds.
Size: about 13 files (`voice_menu.hpp`/`.cpp`, `poll_panel.hpp`/`.cpp`, ui BUILD, `routing.hpp`/`.cpp`, `shell.hpp`/`.cpp`, `shell_panels.hpp`/`.cpp`, `main.cpp`, `scene_script.hpp`/`.cpp`, `scene_viewer.cpp`), modules ui, shell, app, tools; about 110 coder turns. One file over the dozen and four modules: the scene-viewer step (5) may be cut into its own commit series but not dropped, since the panel has no other photographed proof.

### Derived data

- `docs/KEYS.md` voice-menu row (orchestrator): add "Y Vote yes and N Vote no while a vote runs, R Ready / Unready in warmup".
- `scene_script.hpp` Doxygen for `--poll`; no canned scene changes.
- No wire, snapshot, config-schema or hud-file change.

## Acceptance criteria

- With no poll state the menu's root lists exactly Global and Vicinity, and Y, N, R are misses that close it (the key then does its own job), as before this plan.
- While a vote runs the root also lists "Vote yes" and "Vote no"; V Y issues one `PollActionRequest{k_vote_yes}`, V N one `k_vote_no`, the menu closes, and neither key reaches gameplay until released.
- In warmup for a player who may ready up the root lists "Ready", or "Unready" once ready; V R issues `k_toggle_ready`. For a player who may not, R is absent.
- The panel shows whenever the poll state has a vote or a ready standing and the `voice_menu` element is enabled and the menu is closed, in every app mode; it never takes input.
- For a vote of 2 yes, 2 no, 9 eligible, 5 needed: 9 cells, 2 good-coloured from the left, 2 bad-coloured from the right, 5 grey between, the marker after the fifth cell, "2 yes  2 no  5 open", and a time that counts down each second and is replaced when a new state arrives.
- For each team row of a ready standing: `humans` cells, `ready` filled, marker after `humans / 2 + 1`.
- The hint names the bound voice-menu key when the menu can open and the chat commands otherwise (spectating, dead, chat open).
- `scene_viewer --hud configs/default.hud.cfg --poll vote --at 0` and `--poll ready` at `--size 1280x720` and `1920x1080` write shots on which the panel sits above the status box, right of the left speed bar, inside the voice-menu rect, with no row cut for the staged states; with `--voice-menu V` added the menu shows there instead with the Y, N (vote) or R (ready) rows.
- `voiceMenuPath` and `voiceChatText` return what they returned before for both Shazbot calls.

## Test contract

- Tree invariants as stated in `k_voice_menu`'s Doxygen, checked over the array (not by literal indices).
- `voiceMenuAvailability`: empty state; vote only; ready with and without `own_counts`; `own_ready` true and false; both.
- `stepVoiceMenu`: at the root each of G, V (descend), Y, N, R under each availability class (act or miss), an unknown letter, a lowercase letter; at Global and Vicinity S says its call under any availability. A leaf as `at` is a precondition violation, not tested.
- `voiceMenuView`: root rows under each availability class, in tree order; R's label by `own_ready`; titles unchanged.
- `voiceMenuNodeAt`: "V", "VG", "VV" as before; "VY", "VN", "VR" (leaves) nullopt.
- `pollPanelView`: nullopt for the empty state; vote: counts classes (no ballots but the caller's, all voted, yes + no above eligible after a leaver so the clamps apply, eligible 0), time at age 0, one ms before and after a whole second, beyond the remaining time (0 s), each `own`, both hint forms with a key name taken from the argument; ready: one and several rows, marker relation `humans / 2 + 1`, own and hint for the four combinations of `own_counts` and `own_ready`, both hint forms; vote wins over ready. Negative age is a precondition violation.
- Routing (`routeEventStep` with a scripted `FrameInputs`): V then Y with `voice_availability.vote` gives `SendPollAction{k_vote_yes}`, the menu closed and both keys in `voice_menu_keys`; the same without availability gives no command, the menu closed and Y not captured; R likewise for ready.
- `stepShell`: `SendPollAction` yields `requests.poll` with a fresh id; `labels.poll_panel` set when the session view has a poll and the menu is closed, unset while it is open.
- Smoke: a scripted frame sequence through `stepShell` with a session view holding a vote: frame 1 the panel label is set; V down, Y down: one poll request with `k_vote_yes`; a later view without a vote: no panel.
- Must not be tested: node indices, colours, pixel layout, the staged scene-viewer numbers, exact label strings beyond those the Doxygen states.

## Playtest steps

- P-HUD-41 Vote and ready from the V menu (`./play --host` plus two `./play --connect 127.0.0.1`, tdm with `warmup_s` 30, a team picked on each; 3D; 1280x720 and 1920x1080):
  - In warmup. Correct: a READY panel above the status box on all three with one bar per team; V lists "R Ready"; V R fills a cell on every screen within a moment and the entry reads "Unready"; V R again empties it. Wrong: no panel, R missing in warmup, R present once live.
  - Live, one client types `/vote <other map>`. Correct: the VOTE panel replaces nothing else, shows the question, one green cell, the marker at the majority, a countdown from about 30 s; V Y on the second client turns a cell green and the vote passes; repeat with V N on both others: red cells from the right and "vote failed". Wrong: panel only after a chat line scrolls, cells not matching the chat tally, the countdown not restarting on a ballot.
  - Hold a movement key and press V then Y during a vote. Correct: the ballot is cast and Y does nothing else. Press V then Y with no vote: the menu closes and Y does its own job.
  - Spectate (F8) during a vote. Correct: the panel still shows, its hint reads "/y yes   /n no", V does not open the menu.
  - Over-corrected: the panel covering the chat or the status box at either size.

## Sequencing

1. `ui/voice_menu.hpp` / `.cpp`: node field, tree, availability, `VoiceMenuAct`, the two functions with a defaulted `VoiceMenuAvailability{}` parameter; BUILD dep on `//unbound/game:poll_state`. Callers compile unchanged and behave as before (no action available).
2. `ui/poll_panel.hpp` / `.cpp` with its target. Leaf.
3. `shell/routing.hpp` / `.cpp` (`SendPollAction`, `voice_availability`, the handler) and `shell/shell.hpp` / `.cpp` (fill the context, issue the request, `FrameLabels::poll_panel`, pass the availability to `voiceMenuView`).
4. `app/shell_panels.hpp` / `.cpp` `drawPollPanel`; `app/main.cpp` draws it. Then remove the defaults of step 1.
5. Scene viewer `--poll` (`scene_script.hpp` / `.cpp`, `scene_viewer.cpp`).

Not parallel with PLAN-eventlog-lines' step 5 (both edit `scene_viewer.cpp` and `scene_script.hpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source (staged scene numbers and bar sizes are engineering choices; the vote example was recomputed: 9 - 2 - 2 = 5 open, marker after 5).
- [x] Current state cited from code read for this plan; entries that describe earlier plans' results say so.
- [x] No probe: the panel's fit in 240x120 is judged on the staged shots, not derived.
- [x] P-HUD-41 free after 38-40; shot times are 0; no "with tests".
- [x] New edges `ui -> game`, `ui -> world` exist in MAP's direction.
- [x] Blast radius filled in; no tree-wide header; size is at the limit and said so.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
