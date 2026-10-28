# PLAN-match-summary-screen: The extended end-of-match and end-of-map screen per mode

Status: draft
Pair: normal (to confirm when ready)
Backlog source: docs/backlog/game-modes-and-scoring.md (plan 5 of 5: laser-mark -> match-stats -> mode-scoring -> suit-limits -> match-summary-screen), the goal "an extended scoreboard screen, showing some details and highlights of the game" and the per-mode stat lists
Concept sources: guidance/unbound - gameplay.csv rows ",general,scoring in game should teach score-affine players to fullfill their respective role rather than only reflect k/d ratio", ",role dependent,in objective-based game modes scores might differ per role per task"; guidance/unbound - spectating.csv row ",general,""have tools available (hotkeys for players, places, flags; mini stats (see starcraft)) at launch!"""; guidance/unbound - core features.csv row ",""...being a spectator """"e-sport"""""",implies good observer/replay support"; guidance/unbound - menus.csv row ",stats,""we all love bars moving from left to right, right? ...""".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This plan is a draft: it becomes ready after PLAN-match-stats and PLAN-mode-scoring have landed (it reads their final headers) and its open questions are answered.

## Goal

At the end of a match or map, every player and spectator sees a screen built from the server's `MatchSummary`: the mode's stats per player, the winner and the awards with their values. Duel shows each set's two players at the set end and the map winner plus awards at the map end; TDM the same per team, with assists; CTF the flag and role stats per team and the CTF awards. The word "Flag" is left out of every label (backlog: "it is everywhere and clutters the view").

## Scope (as far as decided)

- In:
  - A pure layout leaf in `ui` (`ui/match_summary_layout.hpp`): per mode, the blocks, columns and award lines of a `MatchSummary`, with formatted values (speed in the player's `speed_unit`, times as m:ss.t, distances in m, accuracy in %).
  - Per-weapon accuracy: top 3 and flop 3 weapons per player (duel and TDM).
  - CTF columns: Kills, Assists, Captures, Capture assists, Grabs, Carrier kills, Carrier assists, Returns ("Retrievals" in the draft), Spotted; the role per player (Offense / Defense / Flex) from `SummaryRow::role`.
  - Duel/TDM columns: Kills, Deaths, Damage done, Damage taken, Midairs, Damage per kill, Damage taken per death, and for TDM Assists.
  - Awards from `MatchSummary::awards` (only `k_map` summaries carry them).
  - Drawing in `render:hud` (ImGui, foreground layer, both backends), laid out in the 1280x720 logical viewport (`render/ui_scale.hpp`), so 720p and 1080p are the same layout.
- Out: anything the server does not send; changes to the live Tab scoreboard (`k_stats`).

## Current state (after the two prerequisite plans)

- `SessionView::match_summary` / `map_summary` (`std::shared_ptr<MatchSummaryTag const>`), filled on every session main and in replays (one-shot window 30 s).
- `MatchSummary` / `SummaryRow` / `Award` / `PlayerRole` in `unbound/state/match_stats.hpp`.
- Tab scoreboard: `ui/scoreboard_layout.hpp` (pure) and `render/hud_common.hpp` / `hud_overlays_common.cpp` `drawScoreboard` (one shared ImGui table per board).
- Phases: the summary arrives on the tick the match or map ends; the intermission that follows lasts `intermission_s` (duel 5 s, tdm 10 s, ctf 15 s presets).

## Open questions

1. When does the screen open and close? Recommendation: it opens on its own when a summary arrives during the intermission it belongs to, holding Tab shows the live board instead while held, and it closes when the next warmup starts; a key (new binding, KEYS.md) reopens the last map summary at any time.
2. Duel set summary (5 s intermission): two player cards side by side, or one table? And does the map summary show the per-set history (who won each set) or only map totals?
3. Accuracy ranking: the minimum rounds a weapon needs to rank in top/flop (recommendation: 10, like the best-accuracy award's `k_accuracy_min_rounds`).
4. CTF: show the role as a column, or group each team's players by role?
5. Spectators and replays: same screen? In a replay the summary only survives the 30 s one-shot window; should the replay keep the last summary until the next one?
6. Highlight jump and picture-in-picture (evaluation below): in scope here, or a follow-up plan?

## Evaluation: picture-in-picture replay of a highlight

The backlog asks to evaluate a picture-in-picture replay that jumps to a stat's moment (kill-cam for a kill, a grab cam showing the route fast and the grab in slow motion).

- What already exists: every highlight and award carries its world tick and the other agent (PLAN-match-stats), so the moment can be found. The replay player (`replay/reader.hpp`, `PlaybackClock`) seeks, slows to 25 % and reverses; the kill-cam already plays the killer's first person from a rewind buffer; live spooling keeps the match in memory on a watching client.
- What is missing:
  1. The data at the moment. A client's ring holds only the last 60 s (`replay_ring` 6000 ticks), and live spooling only while watching. A highlight from minute 3 of a 30-minute CTF match is only in a full recording (server `record_replays`, or `client_record_replays` with high fidelity on that client).
  2. A second view. The 3D renderer draws one scene per frame in one render pass; a picture-in-picture needs the scene rendered a second time into a texture (the offscreen renderer `app/offscreen_renderer.hpp` renders one-off PNGs, not per frame) and a second world interpolated from a `ReplayReader` on its own thread. That is a renderer and threading change, not a UI task.
  3. The grab cam is new camera work (route fast-forward then slow motion): a scripted `PlaybackClock` schedule plus a follow camera.
- Recommendation: two follow-up plans after this one. First, a highlight jump: after the match, clicking an award opens the existing replay player on the recording at `moment.tick - 3 s`, following the award's player, at 25 %. It needs a full recording, so the server records by default or the client records the match. Second, picture-in-picture, which needs a per-frame render-to-texture path in `render:backend_3d` and a second replay world thread; plan it only once the highlight jump has shown which moments are worth it.

## Design, acceptance criteria, test contract, playtest steps, sequencing

To be written when the open questions are answered and the prerequisite plans have landed. Constraints already fixed: the layout is a pure `ui` leaf with its own tests (no ImGui in it); values come only from the summary and the game's tables (no duplicated numbers); every column and award holds for every suit and every mode it lists; placement is checked at 1280x720 and 1920x1080.
