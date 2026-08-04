# Game modes plan

Extends the game from "a world you move and shoot in" to **a match with rules**.
The construct is general (mode + options, teams, scoring, phases, map-side mode
data) but only two modes land in this plan:

- **`roam`** — today's free play, formalized: 0 teams, no scoring, no round.
- **`duel`** — 1v1 with a **spectator queue**, modelled as three team slots
  (duelist A, duelist B, spectators). Includes **chat** (to team / to all).

**The design source of truth is [`csvs/unbound - gametypes.csv`]
(../csvs/unbound%20-%20gametypes.csv)** (and `- spectating.csv` for the
spectator side) — read it before extending anything here; this plan does not
restate it. What matters structurally: the eventual set is **ctf** (the
bread-and-butter mode, 5v5 and 9v9), **arena** in three flavours (item maps,
no-item *duel*, team *shootout*), **tdm**, **control**, and the experimental
**roughball**. They must be reachable by adding a scoring rule and map-side
objects, not by reworking this — so they are **declared in the data model and
not implemented** here.

## Decisions taken (user, 2026-07-31)

1. **Hybrid state authority.** Mode rules, scoring and the phase clock live
   **server-side**, beside `GameServer::stats` and fed by the same
   `WorldStepEvents` stream. Only what `stepWorld` must *react to* reaches the
   sim: a **team id per agent** and the **match phase**.
2. **A reliable message sub-stream** carries the one-shot messages (chat lines,
   round transitions) a fire-and-forget datagram cannot. Landed — see STATUS.md;
   route new one-shot messages through `net/reliable_stream`.
3. **Spectators get both cameras, toggled** — follow-cam on a duelist by
   default, a key detaches into the existing fly camera.
4. **Three phases: `warmup` / `live` / `intermission`.** No countdown phase, no
   round-end phase, **no map switching** in this plan.

## How the pieces divide

Two seams, deliberately mirroring ones that already exist:

**In the sim** (`physics`) — the smallest set that makes client prediction of a
match correct, nothing more:

- `MatchPhase` on `WorldState`, **not serialized** — exactly like
  `WorldState::constraint` today. The server announces it and the client
  re-applies it after every `applySnapshot` via a `setMatchOverride` mirroring
  `GameClient::setConstraintOverride`. See STATUS.md's note on the constraint
  for the precedent and the pitfall (a deserialized snapshot defaults, so the
  override must be re-applied every time).
- `friendly_fire` — a single sim rule bit, carried on the same announced,
  non-serialized channel as the phase. The damage path consults it so a client
  predicts a friendly shot correctly.

**Server-side** (`server/GameServer`, beside `stats()`) — everything else:
`ModeRules`, the per-team `ScoreTable` accumulated from `WorldStepEvents`, the
`PhaseClock`, the spectator queue, and the chat ring. Broadcast as metadata,
never in a snapshot — the pattern `k_roster` / `k_stats` / `k_spawn_markers`
already established.

**Map-side** — mode-specific geometry and placement live in the map, per the
doctrine the structures/manifest work just settled: a named-zone list
(`spawn_zone` with an optional team binding) and an `objective` list (a flag
stand for ctf; empty for every other mode). `.fpsmap` is an **unversioned dev
format** (GUIDELINES) — change the layout, regenerate the checked-in assets, no
compat readers.

## Data model

New leaf headers, plain data only, per GUIDELINES' "separate data from
algorithm" (so `physics`, `server`, `net`, `config` and the HUD can all name
these without cycling):

```
world/game_mode.hpp      ModeKind { k_roam, k_duel, k_shootout, k_arena,
                                    k_tdm, k_ctf, k_control, k_roughball }
                         ScoringKind { k_none, k_kills, k_rounds, k_captures }
                         LifeKind { k_continuous, k_round_based }
                         ModeRules { ModeKind, team_count, ScoringKind,
                                     LifeKind, score_limit, time_limit_s,
                                     warmup_s, intermission_s, friendly_fire }
                         k_max_teams, k_spectator_team

physics/match_phase.hpp  MatchPhase { k_warmup, k_live, k_intermission }
```

`ModeRules` is one struct with all options; a mode is a **named preset** of it
(`rulesFor(ModeKind)`), overridable per field from server config. That is what
makes "modes have options" true without a per-mode class hierarchy — and
runtime polymorphism stays out (GUIDELINES), a `switch` on `ModeKind` at the
one or two call sites that need it.

**`LifeKind` is orthogonal to everything else** (user, 2026-07-31) — it is not
a duel property. `k_round_based` = one death and you are out until the next
round (Counter-Strike style); `k_continuous` = respawn inside the round, the
normal tdm/ctf shape. Both combine with any team count, which is exactly what
the CSV's **shootout** is (team arena, round-based, the loser replaced by the
next in line) and what a round-based tdm would be. Duel defaults to
`k_round_based`, roam to `k_continuous`; keep the flag general even though only
duel exercises `k_round_based` in this plan.

**Team `0` is "no team"**, so roam needs no special case: `team_count = 0` and
every agent sits at 0. Spectators are the reserved slot `k_spectator_team`, not
team 0 — a spectator has no body in the world at all.

## Wire protocol

New `MessageType` values (net/messages.hpp):

| Type | Direction | Reliable | Payload |
|---|---|---|---|
| `k_reliable` | both | — | envelope: `seq` + inner datagram |
| `k_reliable_ack` | both | — | `seq` (cumulative) |
| `k_match_state` | server → all | cadence | mode, phase, `phase_ends_ns`, team scores, round index |
| `k_sim_rules` | server → all | cadence + on change | phase + `friendly_fire` (the announced, non-serialized sim state) |
| `k_chat` | client → server | yes | scope (`all`/`team`) + text |
| `k_chat_line` | server → all | yes | `from_agent`, scope, text |
| `k_match_event` | server → all | yes | round start/end, "you are up next", elimination |

`k_match_state` is **convergent** — a client that misses one gets the next on
cadence — so it stays unreliable, like the roster. `k_sim_rules` is convergent
too but also sent immediately on change, because a late phase flip is a
mispredicted tick. The one-shot messages go through the reliable envelope.

`ServerInfoData` gains **mode + phase** so the server browser can show
"duel — live (2/8)". This lands next to ISSUES.md's open "Server-browser stats
summary" item; do them together if that one is picked up first.

## Config

New `server`-domain fields, each a one-line addition to
`config/game_config_fields.hpp`'s descriptor table (which generates the parser,
the serializer, `/schema`, the browser panel and the in-game ImGui menu — see
STATUS.md "Config as data"):

`game_mode`, `team_count`, `score_limit`, `time_limit_s`, `warmup_s`,
`intermission_s`, `friendly_fire`, `respawn_mode`.

**Mode selection is server-config only in this plan** — no in-game vote, no
mid-session mode change. Both are natural follow-ups on `k_match_event`.

## Phases

Phases 1-5 (mode data model, server-side match state, teams in the sim, chat,
the bodiless spectator and its camera, and duel end to end) are landed — see
STATUS.md "Match state", "Teams in the sim", "Chat", "Duel ladder" and "Duel:
the client half". What is left is Phase 6 onward.

### Phase 6 — map-side mode data

Thin here, load-bearing for tdm/ctf later.

- `.fpsmap` gains a named-zone list (`spawn_zone`, optional team binding) and
  an `objective` list; the JSON manifest gains the authoring side, `map_compile`
  bakes and validates them, `map_export` round-trips them.
- The server picks spawn points from the zones matching an agent's team, with
  today's behaviour as the fallback when a map declares no zones.
- **Done when** a map with two team spawn zones puts each duelist on its own
  side, and every existing map still loads and plays unchanged.

### Phase 7 — join flow: spectate first, then team → loadout → spawn

Queued by the user 2026-08-03 (low priority, after the multi-joiner work).
Replaces today's "spawn straight in, pick a team whenever" with one ordered
funnel, and makes the team picker shape itself to the server.

- **You always join as a spectator**, in the map overview, prompted through
  **select team → loadout → spawn point**, in that order. Nothing spawns until
  the funnel completes.
- **The picker follows the server's `team_count`** (already broadcast in
  `k_match_state`). With **no teams** it collapses to **F1 = play**, which puts
  you on the "no team" team — this **retires F5 as a team key** (decision 8's
  F5 = "no team" is superseded). **F8 = spectate** throughout.
- **Switching team always destroys the current ego.** No carrying a body across
  a team change; the funnel restarts at the loadout/spawn step.
- **Team gates spawn zones** — the natural consumer of Phase 6's team-bound
  `spawn_zone` list, so Phase 6 should land first or alongside.
- **Loadouts may be restricted per team by server rules** — declare the seam
  now, do not build per-team loadout tables until loadout data exists
  (ISSUES.md's "Loadouts / HUD tabs are placeholders").
- Update [KEYS.md](KEYS.md) with the retired/changed keys.

### Phase 8 — spectator chat visibility

Queued by the user 2026-08-03 (low priority). **Supersedes the routing choice
made when chat landed** (spectator team-chat reached other spectators only,
because `k_spectator_team` compared equal like any other team).

- A spectator **reads both/all team chats**, each line coloured in **that
  team's own colour** (`render/visuals.hpp`'s `teamColor`, the single source —
  no second table). Requires the server to treat a spectator as a permitted
  recipient of every team scope, which is a deliberate asymmetry: spectators
  see everything, players see only their own team.
- A spectator sending to **all** chat is tagged **`(spec)` in yellow** where a
  team line carries its `(team)` tag.
- `chatLineColor(scope, sender_team, own_team)` already exists and is unit
  tested — extend it rather than adding a parallel path.

## Decisions taken (user, 2026-08-03)

5. **Bots take team ids, but never the duel queue** (revised by the user
   2026-08-03, after playtest — supersedes the earlier "bots stay in `roam`,
   no team slot"). A server option spawns a friendly and an enemy trio so
   friendly fire is testable in local play. Phase 5's rotation stays human-only.
   (ISSUES.md separately tracks bots appearing on the scoreboard.)
6. **Warmup is free play with damage**, exactly as `roam`. No second sim rule
   bit: the damage path is untouched by phase.
7. **Both scoreboard surfaces.** The team-grouped Tab scoreboard, the small
   persistent match HUD (team scores + phase clock, always on) and
   `k_match_event`'s round banners are all landed (STATUS.md).

## Open questions

1. **Team balance.** Nothing enforces even teams. Irrelevant for duel and roam;
   needs an answer before tdm.
