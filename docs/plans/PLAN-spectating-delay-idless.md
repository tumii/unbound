# PLAN-spectating-delay-idless: joiners without an agent id are delayed too, and can log in as admin

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)"
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `PLAN-RUNWAY-spectating.md` decisions D2, D3, D16.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A joiner gets an agent id only with its first body. So a joiner that connects and picks "spectate" has none, and the delay rule, which asks by agent id, calls it live. It cannot log in as admin either, because chat needs an id.

After this plan the rule is asked per joiner, and `/admin <password>` works without an id.

## Decisions (developer, 2026-12-21)

- An id-less joiner that chose to spectate is delayed, and may log in with `/admin`. Its other chat stays unavailable until it has spawned once, as today.
- An id-less joiner that has not picked a team is delayed as well, until it picks one.

## Scope

- In:
  - `GameHost::joinerDelayed(PeerId)`, the one rule; `spectatorDelayed(agent_id)` uses it for a joiner's agent.
  - `/admin` from an id-less joiner.
- Out:
  - What a delayed joiner receives (L2b).
  - Any other command, chat, vote or roster entry for an id-less joiner. An admin without an id is live, but cannot command until it has spawned once.

## Current state (read at 2bfd44427 on `feature/spectating`)

All in `src/unbound/server/game_host.cpp`:
- `spectatorDelayed(agent_id)` (line 810): delay above 0, not the ego, `teamOf == k_spectator_team`, not `isAdmin`, not `GameServer::isQueueEntrant`.
- `applyTeamRequest` (line 1701): for an id-less joiner, a team pick sets `Joiner::pending_team`; `k_spectate` clears it. An id-less joiner with an empty `pending_team` is therefore either undecided or watching.
- `handleDatagram`, case `k_chat` (line 1931): `if (!joiner->agent_id) break;`.
- `isAdmin(agent_id)` (line 804) compares `joiner.agent_id == agent_id`. `Joiner::is_admin` is cleared by a Hello that restarts the stream.
- `admitAdminAttempt(agent)` (line 1405) finds the joiner by agent id, and counts per uid or in `joiner.admin_attempts_ns`.
- `routeChatOrCommand` runs a login through `handleChatOrCommand`; `runAdminLogin` (`src/unbound/server/chat_commands.cpp:561`) has the replies: "usage: /admin <password>", "you are already admin", "admin login is off", "wrong admin password".
- `sendServerLines(joiner, lines)` sends private lines to a joiner without needing an id.

## Design

1. **The rule.** `joinerDelayed(Joiner const&)`, private, is true exactly when `m_spectator_delay_s > 0`, `!joiner.is_admin`, and:
   - with an agent id: `teamOf(id) == k_spectator_team` and `!isQueueEntrant(id)`;
   - without one: `!joiner.pending_team` and the running mode is not a ladder mode (`ladderRounds(m_server.match())`, the function `isQueueEntrant` uses: in duel and slice wars nobody is delayed, D3).

   The public overload takes a `PeerId`.
   `spectatorDelayed(agent_id)` returns `joinerDelayed` of the joiner that owns the id, and false when none does (ego, bot, unknown id).
2. **Admin login without an id.** In case `k_chat`, for a joiner without an id:
   - decode the message and sanitize the text; unless `isChatCommand` accepts it and the parsed verb is `admin`, break as today;
   - with an argument, `admitAdminAttempt` must admit it. Change that function's parameter to `Joiner&`; it answers with `sendServerLines`;
   - the reply text comes from the same rule as `runAdminLogin`. Move that rule into a public function `adminLogin` in `chat_commands.hpp`, sketched below, and let `runAdminLogin` use it;
   - on success set `joiner.is_admin = true` and send the private line "you are admin". There is no broadcast: the joiner has no name in the match.
3. **When it later spawns,** `is_admin` is already on its slot, so `isAdmin(new id)` is true.

### Public API sketch

`src/unbound/server/game_host.hpp`:

```cpp
    /// \brief Whether the joiner on `peer` watches the match delayed.
    /// \detail False when spectatorDelay() is 0, the joiner is held as admin, or no joiner is on
    ///   `peer`. Otherwise, with an agent id: teamOf(id) is k_spectator_team and the id is not a
    ///   queue entrant (GameServer::isQueueEntrant). Without an agent id: it has no pending team
    ///   pick (it has not chosen yet, or chose to spectate) and the mode is not a ladder mode.
    ///   Read at every call: a team pick or an admin login ends the delay at once.
    [[nodiscard]] bool joinerDelayed(PeerId peer) const;

    /// \brief Whether `agent_id` watches the match delayed: joinerDelayed of the joiner that owns
    ///   it; false for the host's ego, a bot or an unknown id.
    [[nodiscard]] bool spectatorDelayed(std::uint64_t agent_id) const;
```

The class Doxygen's "Delayed spectators" entry gains: "A joiner without an agent id may send `/admin <password>`: the same attempt limit and replies as for anyone, sent to it alone; success holds it as admin, answered by the private line "you are admin" and no broadcast. Every other chat line from it is dropped."

`src/unbound/server/chat_commands.hpp`:

```cpp
/// \brief What `/admin <args>` answers a sender who is not the host.
struct AdminLogin {
    bool granted = false;
    std::string line;  ///< the private refusal; empty when granted
};
/// \brief The login rule, checked in this order: no `args` "usage: /admin <password>";
///   `already_admin` "you are already admin"; an empty `password` "admin login is off"; `args`
///   joined by single spaces unequal to `password` "wrong admin password"; else granted. Pure.
[[nodiscard]] AdminLogin adminLogin(std::vector<std::string> const& args, bool already_admin,
                                    std::string_view password);
```

### Blast radius

`bazel query 'rdeps(//..., //src/unbound/server:game_host)'`: 93 dependents. Files: `game_host.hpp`, `game_host.cpp`, `chat_commands.hpp`, `chat_commands.cpp`. About 30 coder turns.

### Derived data

None.

## Acceptance criteria

1. With delay 60 in ctf or tdm, an id-less joiner is delayed after its Hello and after `k_spectate`. After `k_join_team` or `k_auto_team` it is not.
2. In duel and slice wars, and with delay 0, an id-less joiner is never delayed.
3. An id-less joiner's right `/admin` ends its delay; it gets "you are admin" and no other joiner gets a line. A wrong one gets "wrong admin password", and the fourth attempt inside the window gets the "too many admin attempts" line.
4. An id-less joiner's plain chat line and other commands still reach nobody.
5. Every existing `spectatorDelayed` and admin test passes unchanged. `bazel test //...` is green.

## Test contract

- **`joinerDelayed`:** the id-less cases of criteria 1 and 2; an unknown peer; an id-less admin; an id-less admin that then spawns (admin kept, not delayed); a Hello with a new nonce (admin lost, delayed again).
- **`adminLogin`:** each of the four refusals, their order (no args while already admin gives the usage line; already admin with an empty password gives "already admin"), a password with a space, and success.
- **Id-less `/admin`:** criteria 3 and 4. A login with the password unset.
- **Smoke:** delay 60; a joiner says Hello, spectates, is delayed, logs in, is not delayed.
- **Must not be tested:** the attempt limit's numbers beyond the named constants.

## Playtest steps

None; L2b carries them.

## Sequencing

1. `adminLogin`, used by `runAdminLogin`. Test `//src/unbound/server/...`.
2. `joinerDelayed`, with `spectatorDelayed` on top.
3. The id-less `/admin` path.
4. `bazel test //...`.

Each step builds on its own. It shares no file with a HUD or knowledge piece.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function has `\brief`.
- [x] No new number.
- [x] Every "Current state" claim is cited from code read at 2bfd44427.
- [x] No probe needed.
- [x] No playtest step.
- [x] No new dependency edge.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
