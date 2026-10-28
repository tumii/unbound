# PLAN-suit-limits: Per-mode suit caps (duel medium only, TDM thirds), server-refused, client-greyed

Status: ready
Pair: normal
Backlog source: docs/backlog/game-modes-and-scoring.md (plan 4 of 5: laser-mark -> match-stats -> mode-scoring -> suit-limits -> match-summary-screen), section "Add limitations on suit classes"
Concept sources: guidance/unbound - loadout.csv row ",general,""players can choose from three armor classes: light, medium and heavy. All armors provide a certain amount of hitpoints, energy and inventory slots at the cost of weight and air drag. ...""" (the classes being capped); guidance/unbound - gametypes.csv row ",no-item maps (duel-mode),""round-based gameplay, you have to do with what you spawn""". No guidance/deviation-*.md touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A mode can cap how many players of a team field each suit: by default a duelist spawns only in medium, and in TDM at most a third of a team (rounded up) may be heavy and at most two thirds medium. The server refuses a spawn over the cap (authoritative, with a private line); the client greys the capped loadouts so a player rarely hits the refusal. The draft's examples are the contract: in a 1v1 TDM heavy is selectable, in a 4v4 two heavies are.

## Scope

- In:
  - `//unbound/game:suit_cap` (pure cap arithmetic).
  - `ModeRules::suit_cap_thirds` with presets: duel {light 0, medium 3, heavy 0}, tdm {3, 2, 1}, every other mode {3, 3, 3}.
  - Config keys `suit_cap_light`, `suit_cap_medium`, `suit_cap_heavy` (-1 keeps the preset, 0..3 thirds).
  - `SpawnRefusalKind::k_suit_full` in `rules/spawn_gate` (PLAN-mode-scoring's gate) and its line; `GameServer::resetAgent` refuses; `GameHost` refuses a joiner's first spawn before `addAgent` and answers every refusal with a server chat line, also to a joiner without an agent id.
  - `MatchStateData` / `MatchViewState`: `suit_cap_thirds` and `team_population`.
  - Client: `ui::suitAllowedForTeam` becomes the real gate (today a placeholder that allows all); capped loadout buttons are disabled and marked " full"; a pending loadout that became capped is not published and shows "<Suit> is full on your team".
- Out (non-goals and follow-ups):
  - Bots: they are placed by world rebuilds (`spawnBots`, `GameHost::addBot` -> `addAgent`), never through the gated paths; they are exempt from caps, but their bodies count toward a team's suit counts and population.
  - Caps on a living agent's in-place suit change (`GameServer::setAgentWeapons`, tutorial only).
  - Per-team different caps; caps by weapon; any team balancing (ISSUE 26-08-04-09).

## Current state

- `src/unbound/ui/join_flow.hpp` `suitAllowedForTeam(SuitType, team_id)`: a declared seam returning true; called by `shell/funnel.cpp` `chooseLoadout` (refuses the pick when false) and `app/shell_panels.cpp` `drawFunnelPanel` (disables the loadout button when false).
- After PLAN-mode-scoring: `src/unbound/rules/spawn_gate.hpp` (`SpawnRefusalKind::k_no_lives`, `spawnRefusal(match, world, agent_id, team_id)`, `spawnRefusalLine`), `GameServer::spawnRefusalFor`, the `resetAgent` gate, `GameHost` refusal lines for joiners with an id and the ego, the local-play line.
- `rules/match.hpp` `teamPopulation(match, world, team)`: bodies on the team plus ladder entrants recorded on it without a body (every human is a ladder entrant from its first spawn).
- `GameHost` `k_spawn_request` (`game_host.cpp` ~588): a joiner without an id gets `addAgent` + `assignTeam(pending_team)`; with an id `resetAgent`. `deliverPrivateChat(agent, lines)` needs an agent id.
- Wire `MatchStateData` (`net/messages.hpp`): ends with `mode_changes` (u32) then `overtime` (u8); `encodeMatchState`/`decodeMatchState`. `app/session_feed.hpp` `makeMatchView` copies its fields into `MatchViewState` (`render/session_types.hpp`).
- `unbound/common/suit/suit_type.hpp`: `SuitType {k_light = 0, k_medium, k_heavy, k_count}`.

## Design

- New `unbound/game/suit_cap.hpp`, target `//unbound/game:suit_cap` (deps `//unbound/common:suit`). `game_mode.hpp` gains a dep on `//unbound/common:suit` for the array's size (`game -> common` is allowed).
- Population and counts on the server: `n` = `teamPopulation(match, world, team)`, plus 1 when the requester is not counted in it (no body on the team and not a ladder entrant recorded on the team, e.g. a joiner's first spawn). `others` = bodies in `world` on the team whose `spawn.suit_type` is the requested suit, excluding the requester's own body.
- The client reads `n` from the broadcast `team_population` (the server's `teamPopulation` per team), adds 1 unless `match.local_team == team`, and counts `others` from the bodies it sees (`SessionView::others`, every other agent's snapshot body). This matches the server except for a body that changed between broadcasts; the server stays authoritative.
- Refusal feedback: one server chat line `"<Suit> is full on <TEAM> (<cap> of <cap>)"`, e.g. "Heavy is full on CORE (2 of 2)", via a new `GameHost` helper that sends a server line on a joiner's reliable stream whether or not it has an id (`deliverPrivateChat` uses it for joiners with an id).
- Order of refusals in `spawnRefusal`: k_no_lives first, then k_suit_full.
- Numbers: the cap formula `ceil(n * thirds / 3)` and the presets are the backlog draft's ("not more than one third of the players may be heavy, not more than two thirds medium. This limit is round up"; "duelists can only spawn in medium"); 3 thirds = no cap. Wire bytes: `team_population` saturates at 255.
- Wire: `MatchStateData` gains `suit_cap_thirds` (3 x u8 after `overtime`) and `team_population` (k_max_teams + 1 x u8 after it). No snapshot or kernel change.

### Public API sketch

`unbound/game/suit_cap.hpp`:

```cpp
/// \brief A cap of 3 thirds: the whole team may field the suit.
inline constexpr std::uint8_t k_suit_cap_unlimited = 3;

/// \brief How many players of a team of `team_size` may field a suit capped at `thirds`:
///   ceil(team_size * thirds / 3), i.e. (team_size * thirds + 2) / 3.
/// \pre thirds <= 3.
/// \detail thirds 0 -> 0; thirds 3 -> team_size; team_size 0 -> 0. Pure, constexpr.
[[nodiscard]] constexpr std::size_t suitCap(std::uint8_t thirds, std::size_t team_size);

/// \brief Whether one more player may take the suit: `others_in_suit < suitCap(thirds,
///   team_size)`.
/// \pre thirds <= 3; team_size counts the asking player.
[[nodiscard]] constexpr bool suitCapAllows(std::uint8_t thirds, std::size_t team_size,
                                           std::size_t others_in_suit);
```

`unbound/game/game_mode.hpp` (`ModeRules`):

```cpp
    /// Per suit (index = SuitType value), the share of a team, in thirds (0..3), that may field
    /// it (suit_cap.hpp suitCap); 3 = no cap. Presets: k_duel {0, 3, 0} (medium only), k_tdm
    /// {3, 2, 1}, every other mode {3, 3, 3}.
    std::array<std::uint8_t, static_cast<std::size_t>(suit::SuitType::k_count)> suit_cap_thirds{
        3, 3, 3};
```

`src/unbound/rules/spawn_gate.hpp` (extended):

```cpp
enum class SpawnRefusalKind : std::uint8_t { k_no_lives, k_suit_full };

struct SpawnRefusal {
    SpawnRefusalKind kind = SpawnRefusalKind::k_no_lives;
    std::uint8_t team_id = 0;
    suit::SuitType suit = suit::SuitType::k_light;  ///< k_suit_full only
    std::size_t cap = 0;                            ///< k_suit_full only: suitCap for the team
};

/// \brief Whether the requester may not get a body of `suit` on `team_id` now.
/// \pre `suit` is a valid SuitType (not k_count).
/// \detail `agent_id` empty = a requester the server has not minted an id for yet. In order:
///   k_no_lives (PLAN-mode-scoring's rule; needs an agent id, an empty one never matches it);
///   then k_suit_full when `!suitCapAllows(match.rules.suit_cap_thirds[suit], n, others)` with
///   n = teamPopulation(match, world, team_id) + (1 unless the requester has a body on team_id
///   or is a ladder entrant recorded on team_id), others = bodies in `world` on team_id with
///   `spawn.suit_type == suit`, the requester's own body excluded; `cap` = suitCap(thirds, n).
///   Otherwise nullopt. Pure.
[[nodiscard]] std::optional<SpawnRefusal> spawnRefusal(MatchState const& match,
                                                       WorldState const& world,
                                                       std::optional<std::uint64_t> agent_id,
                                                       std::uint8_t team_id,
                                                       suit::SuitType suit);

/// \brief k_no_lives as before; k_suit_full -> "<Suit> is full on <TEAM> (<cap> of <cap>)" with
///   <Suit> = suit::displayName(suit) and <TEAM> = k_team_names[team_id]. Pure.
[[nodiscard]] std::string spawnRefusalLine(SpawnRefusal const& refusal);
```

`src/unbound/server/game_server.hpp`:

```cpp
    /// \brief spawnRefusal(match(), state(), agent_id, team_id, suit) -- for a requester that
    ///   has no id yet pass nullopt and the team it will join.
    [[nodiscard]] std::optional<SpawnRefusal> spawnRefusalFor(
        std::optional<std::uint64_t> agent_id, std::uint8_t team_id, suit::SuitType suit) const;
```

(replaces PLAN-mode-scoring's one-argument form; `resetAgent`'s gate calls it with `agent_id`, `teamOf(agent_id)`, `state.spawn.suit_type`.)

`src/unbound/server/game_host.hpp` (`k_spawn_request` behaviour, in the class `\detail`): a request that is not reserve_only is checked with `spawnRefusalFor` before any body is built: a joiner without an id with `nullopt` and its pending team, with an id with that id and `teamOf`; `respawnLocal` with `k_ego_agent_id`; `spawnPromoted` with the promoted id. A refused request records the reservation marker as today, builds no body, mints no id, and sends one server chat line `spawnRefusalLine` to the requester (an id-less joiner included). Local play does the same check before its `resetAgent` and publishes the line as a server chat line.

`src/unbound/net/messages.hpp` (`MatchStateData`):

```cpp
    /// ModeRules::suit_cap_thirds; three bytes after overtime; decode throws on a byte > 3
    /// ("net message: invalid suit cap").
    std::array<std::uint8_t, 3> suit_cap_thirds{3, 3, 3};
    /// teamPopulation per team id (index 0..k_max_teams), saturated at 255; k_max_teams + 1 bytes
    /// after suit_cap_thirds.
    std::array<std::uint8_t, k_max_teams + 1> team_population{};
```

`GameServer::matchStateData()` fills both. `render/session_types.hpp` `MatchViewState` gains the same two fields; `makeMatchView` copies them.

`src/unbound/ui/join_flow.hpp` (replaces the placeholder):

```cpp
/// \brief Bodies in `bodies` on `team` whose suit is `suit`.
[[nodiscard]] std::size_t bodiesInSuit(std::span<PlayerState const> bodies, std::uint8_t team,
                                       suit::SuitType suit);

/// \brief Whether the local player may pick `suit` for a spawn on `team`, by the announced caps:
///   suitCapAllows(match.suit_cap_thirds[suit], n, others_in_suit) with n =
///   match.team_population[team] + (match.local_team == team ? 0 : 1).
/// \pre `suit` is a valid SuitType; team <= k_max_teams; `others_in_suit` counts other agents'
///   bodies only (bodiesInSuit over SessionView::others).
/// \detail A default MatchViewState (no announcement yet) allows every suit (caps 3). Pure.
[[nodiscard]] bool suitAllowedForTeam(MatchViewState const& match, std::uint8_t team,
                                      suit::SuitType suit, std::size_t others_in_suit);
```

`src/unbound/shell/loadout_notice.hpp`:

```cpp
/// \brief The notice for a spawn whose suit is capped: exactly suit::displayName(suit) + " is full
///   on your team".
[[nodiscard]] std::string suitFullText(suit::SuitType suit);
```

Shell and panel: `chooseLoadout` calls the new `suitAllowedForTeam` with the view's match and `bodiesInSuit(view.others, team, suit)`; `confirmRespawn` does not publish when the pending loadout's suit is not allowed for the funnel's team, sets `loadout_notice` to `suitFullText(suit)` shown now and rewinds the funnel to the loadout step (`loadout_confirmed = false`). `drawFunnelPanel` takes `std::array<bool, 3> suit_open` (computed by its caller with the same call) instead of calling the seam itself; a closed suit's loadout buttons are disabled and their label ends in " full".

Config: `GameConfig::suit_cap_light`, `suit_cap_medium`, `suit_cap_heavy` (int, default -1, IntField -1..3, server domain); `modeRulesFromConfig`: 0..3 sets the suit's thirds, -1 keeps the preset (documented beside the field: unlike the other mode keys, 0 is meaningful here). The three keys in `configs/default.server.cfg` with value -1. `/mode` keeps using the preset (as for every other mode option).

## Acceptance criteria

1. `suitCap` equals ceil(n * thirds / 3) for every thirds 0..3 and every n 0..64; a 1-player team may take one heavy and one medium under the TDM caps; a 4-player team two heavies and three mediums.
2. Duel: a light or heavy spawn request is refused (no body, one line "Light is full on CORE (0 of 0)" style); medium is allowed; this holds for a joiner's first spawn (no id is minted), a respawn, a ladder promotion's replayed request and the listen host's ego.
3. TDM with team size n: the (cap+1)-th heavy (or medium) body on a team is refused for every n from 1 to 16; light is never refused; a player who already has a body of the capped suit and asks again in place is not refused by its own body.
4. Every other mode refuses nothing by default; the config keys change caps per suit; -1 keeps the preset.
5. The funnel panel disables and marks " full" exactly the loadouts the server would refuse, at the 1280x720 and 1920x1080 window sizes (both lay out in the 1280x720 logical viewport; the label stays inside the 220 px button for every shipped loadout name).
6. A pending loadout that became capped before the spawn click is not sent; the notice "<Suit> is full on your team" shows and the funnel is back at the loadout step.
7. Bots are never refused and count toward the caps.
8. `MatchStateData` round-trips the two fields; a cap byte > 3 throws.
9. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `suitCap` / `suitCapAllows`: thirds 0, 1, 2, 3 against n 0, 1, 2, 3, 4, 6, 7 (the relation, plus the draft's examples 1v1 and 4v4 as the documented contract); `others` at cap - 1 and at cap.
- `spawnRefusal`: k_no_lives precedence over k_suit_full; requester counted (body on team; ladder entrant without body) vs not counted (nullopt id; an id on another team); own body excluded from `others`; a teammate's body of another suit not counted; bodies of other teams not counted; caps 3 never refuse.
- `spawnRefusalLine`: both kinds' text.
- `GameServer::resetAgent`: refused over the cap, allowed at cap - 1, allowed for a living agent re-asking its own suit.
- `GameHost` (net session over `LoopbackLink`): duel, an id-less joiner asking light gets the line and no id; asking medium spawns; a promoted duelist whose remembered request was heavy gets the line and no body. TDM two-player team: the second heavy is refused.
- `encodeMatchState`/`decodeMatchState`: round trip with non-default caps and populations; the throw.
- `ui::bodiesInSuit`, `ui::suitAllowedForTeam`: local counted vs not; default view allows all; others at the cap.
- `suitFullText`: the exact text for each suit.
- Shell: `chooseLoadout` refuses a capped suit; `confirmRespawn` with a capped pending loadout publishes nothing, sets the notice, rewinds the funnel.
- `modeRulesFromConfig`: -1, 0, 3 per key.
- Smoke scenario (server test through `GameHost`): tdm, team 1 with four joiners; three ask heavy in turn: two spawn heavy, the third gets "Heavy is full on CORE (2 of 2)" and no body; it then asks medium and spawns.
- Do not test: preset values beyond one preset test per capped mode, label pixel widths (the playtest covers them).

## Playtest steps

- P-SUIT-xx (duel medium only): `./play --host` with `game_mode = duel`, plus one `./play --connect 127.0.0.1`. In the funnel, light and heavy loadouts are greyed with " full"; medium spawns. Wrong: a light spawn appears, or medium is greyed.
- P-SUIT-xx (TDM thirds): `./play --host` with `game_mode = tdm`, `bots = 0`, and three clients on team 1 (four players). Two players spawn heavy; for the others the heavy loadouts read " full" and the panel greys them; force a heavy pick through a stale selection (pick heavy before the second heavy spawns, then let it spawn, then click spawn): the notice "Heavy is full on your team" shows and the funnel is at the loadout step. Check the panel at 1280x720 and 1920x1080: no label runs out of its button.

## Sequencing

1. `//unbound/game:suit_cap` + tests. Builds alone.
2. `ModeRules::suit_cap_thirds` + presets + preset tests.
3. `rules/spawn_gate` k_suit_full (new signature) + `GameServer::spawnRefusalFor` + `resetAgent` gate + tests.
4. `GameHost` first-spawn check, refusal lines to id-less joiners, promotion and ego paths; local play; net session tests.
5. Wire fields + `matchStateData` + `makeMatchView` + codec tests.
6. `ui::bodiesInSuit`, `ui::suitAllowedForTeam`, `suitFullText`, shell `chooseLoadout`/`confirmRespawn`, `drawFunnelPanel` + tests.
7. Config keys + default file + tests; smoke scenario.
Each step builds on its own. Needs PLAN-mode-scoring landed (`rules/spawn_gate`, the gate in `resetAgent`, the refusal lines); not parallel with it.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold: no sim change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
