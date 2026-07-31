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
2. **A reliable message sub-stream** is built first (Phase 0) — chat lines and
   round transitions are one-shot events that a fire-and-forget datagram cannot
   carry. It also subsumes ISSUES.md's "Hit-confirm delivery is loss-tolerant
   one-shot".
3. **Spectators get both cameras, toggled** — follow-cam on a duelist by
   default, a key detaches into the existing fly camera.
4. **Three phases: `warmup` / `live` / `intermission`.** No countdown phase, no
   round-end phase, **no map switching** in this plan.

## How the pieces divide

Two seams, deliberately mirroring ones that already exist:

**In the sim** (`physics`) — the smallest set that makes client prediction of a
match correct, nothing more:

- `PlayerState::team_id` (`std::uint8_t`; `0` = no team / FFA). Rides the
  snapshot; delta compression makes a constant field free.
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
| `k_team_request` | client → server | yes | requested team, or spectate |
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

### Phase 0 — reliable message sub-stream

The netcode prerequisite. A thin layer over the existing `Channel`: sender keeps
an outbox of unacked `(seq, payload)`, resends on a timeout, receiver acks
cumulatively and delivers in order, dropping duplicates. Deliberately **not** a
full reliable-ordered stream for everything — snapshots and inputs stay
fire-and-forget, which is the whole point of the design.

- New: `net/reliable_stream.{hpp,cpp}`, `k_reliable` / `k_reliable_ack`.
- Works under **every** transport (`UdpChannel`, `WebSocketChannel`,
  `LoopbackLink`) — it sits above `Channel`, so it must not assume datagram
  loss semantics that WebSockets do not have.
- Repoint `k_hit_confirm` at it and close that ISSUES entry.
- Tests: loss/reorder/duplicate injection over `LoopbackLink`; a full session
  over `UdpChannel` and `WebSocketChannel` (extend `udp_session_test` /
  `ws_session_test`).
- **Done when** an injected 30 % loss link still delivers every reliable
  message exactly once, in order, and the existing session tests are unchanged.

### Phase 1 — mode data model + server-side match state

- `world/game_mode.hpp`, `physics/match_phase.hpp`, `rulesFor(ModeKind)`.
- `GameServer` gains `ModeRules`, a `PhaseClock` and a per-team `ScoreTable`
  fed from the event stream it already consumes for `stats()`.
- The warmup → live → intermission → warmup machine, driven by tick count only
  (no wall-clock — the server's clock is the tick, as everywhere else).
- `k_match_state` + `k_sim_rules` broadcast; `GameClient::setMatchOverride`.
- Config fields; `roam` is the default preset and behaves **exactly** as today
  (phase pinned `live`, no scoring, no teams).
- Tests: `game_server_test` phase transitions on score limit / time limit /
  player count; a client applying `k_sim_rules` after `applySnapshot`.
- **Done when** `roam` is indistinguishable from today's play and a scripted
  server walks the phase machine.

### Phase 2 — teams in the sim

- `PlayerState::team_id` + serialization; `friendly_fire` consulted in the
  damage path so prediction stays correct.
- `k_team_request` → server assigns (validating against `team_count`), the
  snapshot carries it.
- Team selection UI: an ImGui screen reachable from the existing map/spawn
  screen — team pick sits naturally beside the suit/loadout pick already there.
- Rendering: team tint on nameplates and capsules. Note the existing rule —
  identity colors come from the roster; team color must **not** duplicate a
  color table, it belongs in `render/visuals.hpp` like every other shared
  visual.
- Tests: friendly-fire on/off damage in `physics`; team assignment rejection.
- **Done when** two clients can pick teams and friendly fire respects the rule.

### Phase 3 — chat

- `k_chat` / `k_chat_line` over the Phase 0 stream; server validates scope
  (a `team` line goes only to that team) and caps length like player names.
- Server keeps a small ring of recent lines; a joiner gets it on connect so it
  is not talking into a void.
- Client: an ImGui chat overlay (recent lines fading out, a bound key opens the
  input, a second bind for team-scope). Input capture must release mouselook
  the same way `config_menu` does.
- **Done when** two clients exchange all-chat and team-chat correctly, with a
  spectator seeing all-chat.

### Phase 4 — spectators

`csvs/unbound - spectating.csv` names **three** kinds: in-game (a normal client
flying as a ghost), out-of-game (a demo player on a delayed server-side stream,
for casters), and overview (a minimap-level view). **Only in-game lands here**;
the other two are demo-system work and are out of scope.

- `k_spectator_team`: no body, no spawn, excluded from scoring and the
  scoreboard's live rows.
- Camera: follow-cam on a chosen target reusing the chase/first-person path,
  a key cycles targets, a key detaches into the existing F5 fly camera and
  back (the CSV's "fly around as ghost").
- HUD: queue position and who is up next. The CSV's "hotkeys for players/
  places/flags + mini stats, at launch" is the eventual bar — note it, do not
  build it here.
- **Done when** a third client joining a duel becomes a spectator, watches
  either duelist, and can free-fly.

### Phase 5 — duel

- The queue: joining players land in spectators; the server promotes the top
  two into the duelist slots at each `warmup`.
- `LifeKind::k_round_based`: an eliminated duelist is out for the remainder of
  the round, so a **round ends on the first kill** (or `time_limit_s`) and
  `score_limit` counts **rounds won** — the match ends when a duelist reaches
  it.
- Flow: `warmup` until two duelists are present → `live` → round ends →
  `intermission` (short, between rounds) → `live` again; on match end,
  `intermission` rotates the queue and returns to `warmup`.
- Per the CSV, duel is the **no-item** arena flavour: "you have to do with what
  you spawn" — no pickups, nothing extra to build here.
- `k_match_event` drives the on-screen round banners.
- **Done when** three-plus clients can play a continuous duel ladder with
  correct rotation, scores and chat.

### Phase 6 — map-side mode data

Thin here, load-bearing for tdm/ctf later.

- `.fpsmap` gains a named-zone list (`spawn_zone`, optional team binding) and
  an `objective` list; the JSON manifest gains the authoring side, `map_compile`
  bakes and validates them, `map_export` round-trips them.
- The server picks spawn points from the zones matching an agent's team, with
  today's behaviour as the fallback when a map declares no zones.
- **Done when** a map with two team spawn zones puts each duelist on its own
  side, and every existing map still loads and plays unchanged.

## Open questions

1. **Bots.** Do bots take team slots, and can they enter the duel queue? The
   simplest answer (bots stay in `roam`, are excluded from duel) keeps Phase 5
   small. Relatedly, ISSUES.md already tracks bots appearing on the scoreboard.
3. **Team balance.** Nothing enforces even teams. Irrelevant for duel and roam;
   needs an answer before tdm.
4. **Scoreboard vs match state.** The Tab scoreboard is per-agent today. Team
   modes want a team-totals header above it — same overlay or a separate one?
5. **Warmup respawn policy.** In warmup, is play free-for-all with damage
   (a practice round) or is damage off? Assumed: free play with damage, as
   roam.
