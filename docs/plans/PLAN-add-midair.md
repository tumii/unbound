# PLAN-add-midair: a hit on an airborne opponent by the round's own contact is a MIDAIR, with a ka-tching cue, a "midaired" kill line and a per-player count

Status: ready (developer answers D1-D5 folded in 2026-10-06)
High pair: no (an events-only sim change plus one transient round field, one wire message, one new cue; no WorldState serialization, snapshot or kernel change)
Backlog source: docs/backlog/add-midairing.md
Concept sources:
- `csvs/unbound - numbers - weapons.csv`: the bullet rows ",pistol,sa,small projectile,3000,fast,low,-,medium,,,", ",shotgun,sa,large projectile,3000,slow,low (high burst),-,tiny,fixed spread pattern,,", ",small chaingun,s,large projectile,3000,fast,medium,-,none,spinup 0.25[s],," (m, l alike); the lead-worthy rows such as ",small disc launcher,s,perfect aerodynamic,500,medium,medium+,medium,none,"medium direct hit dmg, explodes after 5[s] travel time",,"; the arm-slot text "replace throwing arm with a) railgun (nigh-hitscan, only 3/4/5 shots)"; the pack row ",spider,"[passive] max jump charge * 3, cc-dmg * 1.5 [active] clamp to wall",".
- `csvs/unbound - weapons - public summary.csv`: ",railgun,"as many shots as grenade slots, shots special reeeealy fast projectile"", ",grappling hook,"as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage"".
- `csvs/unbound - gunplay.csv`: ",weapons,are designed to be customizable and well balanced; this game will have almost no hitscan and even less oneshotting".
- `csvs/unbound - movement.csv`: ",general,"puts you perpendicular to floor/wall, camera roll/pitch only influenced very little"" and ",on wall: forward + ski,"wallrun/-slide (accelerate up to normal run speed, slide above)"" (skiing and the wall lock are surface contact, not flight).
- `csvs/unbound - core features.csv`: ",first person shooter with high skill ceiling with focus on...," / ",...competetive play,this implies priority on player-i/o including netcode".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The draft, quoted:
- "if you hit a player mid-air, i.e., they are not clamped or grounded, you get an audio cue (satisfying ka-tching)"
- "if a player is killed with a midair, the text changed from killed to midaired"
- "this DOES NOT apply to bullet-type weapons (chaingun, pistol,...) or the railgun"
- "number of midairs is a stat that is kept -> an extended scoreboard shows it, once its added."

## Developer decisions (2026-10-06)

- **D1 Only the hit's own cause counts.** A hit is a midair candidate only when the round's contact was with the target player. That is the direct impact, plus, for a round that ends on that contact and explodes, the blast that this contact triggered, dealt to that same player.
  - An explosion triggered by anything else never counts, even when its blast hits an airborne player. That covers ground, terrain, structure, deployable and other geometry contacts; a fuse, lifetime or proximity trigger; and hitting another round.
  - A target launched by such a splash and then hit directly does count.
  - No new per-body state ("launched by splash"), no snapshot change.
  - The developer's words: "make sure juggling does not count by checking if an explosion was caused by a player or geometry/ground hit", disambiguated as "only the hit's own cause".
- **D2** No minimum height or air time.
- **D3** The ka-tching replaces the pling on a midair confirmation.
- **D4** The count is kept server-side in `PlayerStats` only; the extended-scoreboard plan carries it to clients.
- **D5** "Grappled does count": a target hanging on a grapple cord is airborne.

## Planner decisions

- R1 **Airborne, from the target's stepped body** (D2, D5). A target is airborne when its `AgentBody` has none of `grounded`, `skiing`, `ski_locked`. The body is the one `step()` produced on the hit tick, which `resolveProjectileCollisions` sweeps and the blast pass reads.
  - `grounded` (end of step, `physics_world.hpp` step rule 12) already means: feet within `k_ground_epsilon_mm` of bearing terrain, a walkable structure or deployable top (`structure_supported`), or skiing within `k_ski_layer + k_ski_layer_ramp` (150 mm).
  - `skiing` adds a ski field engaged anywhere within `k_ski_range` (500 mm).
  - `ski_locked` is the wall lock, the draft's "clamped". The old structure attach and the spider pack's "clamp to wall" both became the ski lock in PLAN-ski-and-attach-remodel. A stepped `ski_locked` implies `skiing`; it is still tested on its own so a hand-built body reads the same.
  - Not read: jetting, velocity, a grapple cord (D5), a carried flag, the spawn hold, the suit, the slice clamp.
  - Reason: these three flags are authoritative per tick and are exactly the support states `step()` computes; no new state, no map query.
- R2 **Weapon exclusion is a property of the projectile body.**
  - New data field `ProjectileDescription::midair` (default `false`): `true` for `k_ball`, `k_disc`, `k_bolt`, `k_grenade`, `k_mine`, `k_mortar_shell`; `false` for `k_none`, `k_bullet_light`, `k_rail_slug`, `k_grapple_hook`, `k_flag`.
  - One table read, `weapon::countsMidair(WeaponType)`, sits next to `isArmThrowable`.
  - Reason: the draft's "bullet-type" is the CSV's "small/large projectile" at 3000 km/h, all of which fire `k_bullet_light`. The railgun is the only `k_rail_slug`. A future bullet weapon is excluded with no code change, and a new body opts in.
- R3 **How a hit is delivered (D1), with one rule.** `HitDelivery` in `physics/midair.hpp` names the three cases `isMidairHit` distinguishes:
  - `k_direct`: the round's own contact with the target in `resolveProjectileCollisions`. This includes an unarmed round bouncing off the body and a sticky round attaching to it.
  - `k_own_contact_blast`: the blast of a round whose contact with this same target ended it this tick, dealt to that target.
  - `k_other`: every other blast and every non-projectile hit. Other blasts are surface, terrain, structure, deployable, fuse, lifetime, proximity, round-round, a mine, a sticky round's timer after attaching, and the contact blast reaching a bystander. Non-projectile hits are melee, environment and collision.
  - `isMidairHit` is false for `k_other`, so a juggle by a ground splash never counts, while a later direct hit on the launched target does.
- R4 **Where the trigger is known.** `Explosion` carries no cause, and it is part of `WorldState::explosions`, so it stays untouched. The trigger is known only in `resolveProjectileCollisions`, in the branch where a non-sticky round's agent contact sets `should_despawn` (`projectile.cpp`, the `if (!rule.sticks || attach_fuse <= 0 * ns) { should_despawn[i] = true; continue; }` after a direct hit).
  - That branch records the struck agent on the round in a new transient field `ProjectileState::struck_agent` (`std::optional<std::uint64_t>`, because the local ego's agent id is 0). `resolveProjectileCollisions` resets it on every round at its start.
  - It follows the convention of the other transient round fields, which `sync/serialization` does not write (`impact_solid`, `stuck_this_tick`, `bounced_this_tick`). So there is no wire, snapshot or replay change, and the kernel identity hash is unchanged.
  - Every other despawn leaves it empty: proximity detonation (its own branch, before the direct sweep), stepProjectile's surface contact or fuse, round-round, lifetime, attach (no despawn), bounce (no despawn).
  - Every explosion trigger the developer listed therefore reads as "not this player's contact" by construction. The explosion pass in `stepWorld` is the one place that turns `struck_agent` into `k_own_contact_blast`.
- R5 **Opponents only.** Never a self-hit; a disc jump is not a midair. Never a team-mate, even with `friendly_fire = 1`: hostility is `damageLands`'s friendly-fire-off rule (either team 0, or the teams differ). With friendly fire on, a team-mate hit still gets the ordinary hit duo.
- R6 **One midair per contact, one rule for kills.**
  - `DamageEvent::midair` is set on the direct event and on the contact blast's event on the contacted target. Both belong to the same hit.
  - `DeathEvent::midair` is the attributed (fatal, last `amount > 0`) DamageEvent's `midair`: judge the fatal hit itself (D1).
    - A midair direct hit finished by its own contact blast is a midair kill.
    - A midair direct hit followed in the same tick by a ground splash that kills is not.
    - A crash that kills ("rammed") never is.
  - `PlayerStats::midairs` counts contacts. It adds 1 per `k_projectile` midair event, and 1 per `k_explosion` midair event only when the tick holds no `k_projectile` midair event with the same `source_owner` and `target_agent`. That last case is a contact blast carrying the hit alone, which happens only when the direct contact dealt nothing.
    - Accepted edge case: two contacts by one shooter on one target in one tick, one of which dealt no direct damage, count once.
- R7 **The sim marks, the server decides; the cue (D3).**
  - The flags are computed from the server's and host's authoritative state. A joined client's prediction computes them from an extrapolated remote target, and nothing reads them there.
  - The joined shooter learns of a midair only from `k_hit_confirm`, which gains a `midair` byte. There is no predicted ka-tching; the predicted thump is unchanged.
  - Per tick one confirmation, `hitConfirmFor(events, shooter)`; it is a midair when any confirmed hit that tick was one.
  - Local and host: thump and ka-tching together. Joined client: thump at once, then the ka-tching one round trip later instead of the pling.
  - Replay and spooling play no hit cues today, and this plan adds none.
- R8 **Kill line.** `"[killer] midaired [victim] with {weapon}"`: the same segments, tint and tone as the "killed" line, only the verb changes. It is carried on the existing `k_match_event` as `MatchEventData::value = k_kill_value_midair` (1) for a `k_kill`. `value` is already on the wire, so there is no layout change, and replays and the kill-cam get the line for free.
- R9 **Formats.** No change to `WorldState`'s serialized content: snapshot format stays 61, `k_kernel_identity_hash` unchanged, replay format unchanged. Changed:
  - the `k_hit_confirm` payload: type byte, u64 target, u8 midair. Client recordings store it, but no reader decodes it.
  - `decodeMatchEvent` rejects a `k_kill` whose value is neither 0 nor 1.
  - No version bump and no back-compat reader.

## Goal

Hitting a flying opponent with a round that had to be led is the signature skill shot of the Tribes lineage. Today the game cannot tell it from any other hit. This plan makes the server recognise it from authoritative state and from the hit's own cause, so a juggle off the ground is not rewarded but the follow-up direct hit is. The shooter hears a distinct reward cue on every live path, a kill by one reads "midaired" in the feed, and the count is kept for the extended scoreboard. This serves TARGET.md's "high skill ceiling", horizon 2 (richer sound design from the event stream) and horizon 3 (stats derived from sim events).

## Scope

- In:
  - I1 `ProjectileDescription::midair` and `weapon::countsMidair` (R2).
  - I2 `physics/midair.hpp`: `HitDelivery`, `isAirborne`, `isMidairHit` (R1, R3, R5).
  - I3 `ProjectileState::struck_agent`, set and reset by `resolveProjectileCollisions` (R4).
  - I4 `DamageEvent::midair` (direct and contact blast); `DeathEvent::midair` (R6).
  - I5 `PlayerStats::midairs` and its fold (R6, D4).
  - I6 `k_kill_value_midair`, the server's `k_kill` carrying it, and decoder validation (R8).
  - I7 `eventLogLineFor` says "midaired" (R8).
  - I8 `SoundKind::k_hit_midair`, its recipe and voice rules (D3).
  - I9 `HitConfirmData` on `k_hit_confirm`, `hitConfirmFor`, the host sending it, `hitConfirmSoundEvent`, `authoritativeHitSounds`, and the joined client playing it (R7).
- Out (non-goals; follow-ups at the end):
  - a scoreboard column or `k_stats` field (D4);
  - the extended scoreboard;
  - hang time, height or other midair stats;
  - a minimum height (D2);
  - a "launched by splash" body flag (D1);
  - a midair hit-marker visual;
  - a "MIDAIR" banner or announcer;
  - spectators hearing the followed player's cue;
  - replay playback of hit cues;
  - the kill-cam label;
  - the scene viewer's scripted event-log lines;
  - mine and melee midairs.

## Current state

- **Events** (`src/unbound/physics/events.hpp`, `:types`): `DamageEvent{source_owner, target_agent, amount, position, velocity, source, weapon, flag_drop}` and `DeathEvent{killer, victim, cause, weapon}`. STATUS "Game-event stream" and "Scoreboard SCORE column, event stream causes, event log".
- **Direct hits** (`src/unbound/physics/projectile.cpp` `resolveProjectileCollisions`, ~696-1114).
  - Proximity detonation is its own branch (~784-801, `should_despawn[i] = true; continue;` before the direct sweep).
  - The direct sweep picks the nearest agent. A hit pushes `DamageEvent{..., k_projectile, weapon, flag_drop}` when `removed > 0 || flag_drop != k_none` (~919).
  - After that, a bouncing round `continue`s, a sticky one attaches, and every other one sets `should_despawn[i] = true` (~929).
  - The target is `(*agents)[best_agent]`, the body stepped this tick. The owner's team is `teamOfAgent(*agents, owner)`.
  - `should_despawn` is written back at ~1114.
- **Blasts** (`src/unbound/physics/world_step.cpp`, ~401-427): for every round with `should_despawn` and an explosion, `applyExplosionForce(explosion, ..., p.owner, p.owner_team, &next.agents, ..., damage_out, ...)` appends `k_explosion` events. The mine chain follows (~429-464).
  - `Explosion` (`physics/explosion.hpp`: position, `source_weapon`, `spawn_timestamp`) carries no trigger.
  - The round's transient `impact_solid`, `stuck_this_tick` and `bounced_this_tick` are not written by `sync/serialization.cpp`.
- **Death attribution** (`world_step.cpp` ~535-550): killer, cause and weapon come from the LAST `local_damage` event on the victim with `amount > 0`.
- **Support flags** (`src/unbound/physics/state.hpp` `AgentBody`): `grounded`, `structure_supported`, `skiing`, `ski_locked`, written by `step()` (`physics_world.cpp` ~1827-1837). STATUS "One ski field for floors, slopes and walls".
- **Bodies** (`unbound/common/weapon/projectile_type.hpp`, `projectile_description.hpp`, `projectiles.hpp`; `weapon::projectile(w)` in `weapons.hpp`): pistol, shotgun and chaingun s/m/l fire `k_bullet_light`; the railgun fires `k_rail_slug`.
- **Stats** (`src/unbound/server/game_server.hpp` `PlayerStats`, `foldStats`; accumulation in `GameServer::tick`, `game_server.cpp` ~823-837). The kill `MatchEventData` is built in `advanceMatchPhase` (~985-1007), and its `value` is unused for `k_kill`. No extended scoreboard exists (backlog `housekeeping.md`).
- **Kill feed** (`src/unbound/ui/event_log.hpp` `eventLogLineFor`, the k_kill "otherwise" branch) builds `[other][" killed "][subject][" with "][weapon]`.
  - ISSUES "Event-log leftovers" (a): the box ends under the speed column at 720p.
  - ISSUES overcharge leftovers: "the kill feed clips at the right edge".
- **Hit duo** (PLAN-sound-design-pass `e6c51b4`; STATUS "Sound"; PLAYTEST §GY 1083):
  - `audio/sound_types.hpp` `k_hit_local`/`k_hit_confirmed`; `audio/sound_cues.cpp` `hitLocalRecipe`, `hitConfirmedRecipe` (`k_duo_ratio` 32), `isPositional` (explicit false list, `default: true`), `voiceClass`; `audio/voice_budget.cpp` `isMonophonic`.
  - `app/sound_feed.{hpp,cpp}` `hitSoundEvent` and `authoritativeHitSounds`.
  - `app/session.cpp`: `pushAuthoritativeFeedback` (local and host). The joined client plays `k_hit_confirmed` on each `k_hit_confirm` (~2867, not decoded today) and `k_hit_local` on `PredictedTick::local_hit` (~3142).
- **Hit confirm wire**: `net/messages.hpp` `encodeHitConfirm(std::uint64_t)`/`decodeHitConfirm` (stamped i64), sent by `GameHost::tick` (`server/game_host.cpp` ~1018-1027, first hit per tick, reliable). It is recorded only in client-role replays (`replay/stream_memory.cpp`).
- ISSUES touched: none closed.

## Design

Modules touched:
- `unbound/common/weapon`: data and one predicate.
- `src/unbound/physics`: `:types` gets the new header-only `midair.hpp`, plus `projectile.hpp` and `events.hpp`; `:sim` gets `projectile.cpp` and `world_step.cpp`.
- `src/unbound/world`: `match_event.hpp`.
- `src/unbound/server`: `game_server`, `game_host`.
- `src/unbound/net`: `messages`, `game_events`.
- `src/unbound/ui`: `event_log.hpp`.
- `src/unbound/audio`: `sound_types.hpp`, `sound_cues`, `voice_budget`.
- `src/unbound/app`: `sound_feed`, `session.cpp`, plus prose in `session.hpp` and `main.cpp`.

No new package edge and no new Bazel target besides `midair.hpp` in `//src/unbound/physics:types` `hdrs`. Threads unchanged. No config keys or bindings (KEYS.md unchanged).

### Data and rules

1. `projectile_description.hpp`: add `bool midair = false;` after `beam`. `projectiles.hpp`: set `.midair = true` on the `k_ball`, `k_disc`, `k_bolt`, `k_grenade`, `k_mine` and `k_mortar_shell` rows.
2. `weapons.hpp`: `countsMidair(WeaponType w)` returns `describe(projectile(w)).midair`.
3. `src/unbound/physics/midair.hpp` (new, header-only; includes `state.hpp` and `unbound/common/weapon/weapons.hpp`): `HitDelivery`, `isAirborne`, `isMidairHit`.

### Sim

4. `projectile.hpp` `ProjectileState`: add `std::optional<std::uint64_t> struck_agent;` (transient, beside `bounced_this_tick`). `sync/serialization` stays untouched, so it is not written; a decoded round has it empty.
5. `projectile.cpp` `resolveProjectileCollisions`:
   - In the first per-round loop, `(*projectiles)[i].struck_agent.reset()` on every round.
   - In the direct-hit `DamageEvent` push, the ninth member is `removed > 0 && isMidairHit(HitDelivery::k_direct, (*projectiles)[i].weapon, owner, teamOfAgent(*agents, owner), agent)`. It is evaluated on `agent` stepped this tick, after `applyDamage`, which touches no support flag.
   - In the non-sticky despawn branch right after the hit (`should_despawn[i] = true; continue;`), first set `(*projectiles)[i].struck_agent = agent.agent_id`.
   - No other branch sets it.
6. `events.hpp`: `bool midair = false;` appended to `DamageEvent` (after `flag_drop`) and to `DeathEvent` (after `weapon`). Existing positional initializers stay valid.
7. `world_step.cpp`, round blast pass: record `std::size_t const first = damage_out->size();` before `applyExplosionForce`. When `p.struck_agent` is set, mark every appended event `e` with `e.source == k_explosion` and `e.target_agent == *p.struck_agent` as `e.midair = e.amount > 0 && isMidairHit(HitDelivery::k_own_contact_blast, p.weapon, p.owner, teamOfAgent(next.agents, p.owner), <the agent with that id in next.agents>)`. When that agent is absent, leave it false.
   - The mine chain never marks.
   - This is the one place a blast's cause is read.
8. `world_step.cpp`, death attribution: carry `it->midair` from the attributed event (the same loop that copies `cause`/`weapon`) into `DeathEvent{killer, victim, cause, fired_by, midair}`. A death with no attributed event keeps false.
9. `stepWorld` stays pure and deterministic. `struck_agent` is a function of this tick's state, and the event flags are functions of state and events. The serialized `WorldState` is byte-identical to before for every input, and the kernel identity hash pins it.

### Server, match events, feed

10. `PlayerStats::midairs` (`std::int64_t`, appended after `returns`). `foldStats` adds it. `GameServer::tick` counts it from the tick's damage events per R6.
11. `world/match_event.hpp`: `inline constexpr std::int32_t k_kill_value_midair = 1;` plus a `k_kill` row in the field table. `advanceMatchPhase` sets `kill.value = e.midair ? k_kill_value_midair : 0`. `DeathEvent::midair` already implies `killer != victim` and a projectile or explosion cause.
12. `net/messages.cpp` `decodeMatchEvent`: after reading `value`, throw `std::runtime_error("net message: bad kill value")` when `kind == k_kill` and `value` is neither 0 nor `k_kill_value_midair`.
13. `ui/event_log.hpp`: in the k_kill "otherwise" branch the verb segment is `" midaired "` when `event.value == k_kill_value_midair`, else `" killed "`. The "k-ed out" and "rammed" branches ignore `value`.

### Wire and cues

14. `net/messages.hpp`: `HitConfirmData{target_agent, midair}`.
    - `encodeHitConfirm(HitConfirmData const&)` writes type byte, u64 LE target, u8 midair.
    - `decodeHitConfirm` returns `HitConfirmData`.
    - This replaces the stamped form; `encodeStamped` stays for ping/pong.
15. `net/game_events.hpp`: `hitConfirmFor(events, agent_id)`. In `GameHost::tick`, replace the first-hit loop with `if (auto c = hitConfirmFor(m_server.events(), *joiner.agent_id)) joiner.reliable.send(encodeHitConfirm(*c));`.
16. Audio:
    - `sound_types.hpp`: add `k_hit_midair` after `k_hit_confirmed`. No table is indexed by `SoundKind`.
    - `sound_cues.cpp`: `hitMidairRecipe()` and its `cueRecipe` case. Add `k_hit_midair` to `isPositional`'s explicit false list; its `default` is `true`, so forgetting this would place the cue at the world origin. `voiceClass` maps it to `k_feedback`.
    - `voice_budget.cpp` `isMonophonic` includes it.
    - It is not in `hasRemoteTimbre`.
17. Ka-tching recipe. These are engineering seeds, tuned by playtest; only the Doxygen relations are contract.
    - Nominal pitch: `k_midair_ratio = 48.0` × `hitLocalRecipe().nominal_hz` (55 Hz) = 2640 Hz. That is 1.5 × the pling, a fifth above it.
    - Recipe gain 0.26.
    - The "ka", delay 0:
      - noise, band-pass glide 4000 -> 2500 Hz over 20 ms, q 1.5, attack 0.5 ms, decay 30 ms, gain 0.9;
      - square 330 -> 220 Hz over 15 ms, through a 1500 Hz low-pass, decay 25 ms, gain 0.35.
    - The "tching", delay 60 ms:
      - sine 2640 Hz, attack 1 ms, decay 420 ms, gain 1.0, fm_ratio 1.41, fm_index 0.5, tremolo 11 Hz depth 0.2;
      - sine 2.76 × 2640 Hz, decay 260 ms, gain 0.35;
      - noise, high-pass 6000 Hz, attack 1 ms, decay 90 ms, gain 0.25.
18. `app/sound_feed`:
    - `hitConfirmSoundEvent` (new).
    - `authoritativeHitSounds` is now defined over `hitConfirmFor`.
    - `hitSoundEvent`'s `\pre` also admits `k_hit_midair`.
19. `app/session.cpp`, joined client `case MessageType::k_hit_confirm`: decode, keep `setHit(...)`, then push `hitConfirmSoundEvent(confirm, nowNs(), spool.live_epoch_ns)`. Decode failures follow the neighbouring `k_damage_taken` case. The predicted thump, `pushAuthoritativeFeedback`, `publishHitConfirmation` and `isLocalConfirmedHit` are unchanged. Update the `k_hit_confirm` prose in `session.hpp` (~645) and `main.cpp` (~1136).

### Numbers

| Value | Where | Source |
|---|---|---|
| `midair` per body (6 true, 5 false) | `projectiles.hpp` | draft "DOES NOT apply to bullet-type weapons ... or the railgun"; numbers-weapons payload column; R2 |
| airborne flags `grounded`, `skiing`, `ski_locked` | `midair.hpp` | draft "not clamped or grounded"; D2, D5; R1 (existing ski and ground constants unchanged) |
| deliveries counted: `k_direct`, `k_own_contact_blast` | `midair.hpp` | D1 |
| `k_kill_value_midair = 1` | `world/match_event.hpp` | engineering: the one non-zero value of a flag carried in `value` |
| midair byte 0/1 | `k_hit_confirm` | engineering, like `k_stats`'s `present` byte |
| `k_midair_ratio = 48` (1.5 × pling), 60 ms ring delay, layer values | `sound_cues.cpp` | engineering seeds (consonance with the duo's `k_duo_ratio` 32); playtest tunes |

### Public API sketch

```cpp
// unbound/common/weapon/projectile_description.hpp, in struct ProjectileDescription
    /// Whether a hit by this body on an airborne opponent can be a midair (read through
    /// weapon::countsMidair): true for bodies a shooter must lead (ball, disc, bolt, grenade, mine,
    /// mortar shell), false for bodies too fast to need a lead (the bullet, the rail slug: the
    /// draft's "bullet-type weapons ... or the railgun") and for bodies that never hit an agent
    /// directly (none, grapple hook, flag). A new body is false until its row says otherwise.
    bool midair = false;

// unbound/common/weapon/weapons.hpp
/// @brief Whether a hit by \p w can count as a midair: `describe(projectile(w)).midair`
/// @details the only place the rule is read; no weapon list. False for every weapon firing
///          \ref ProjectileType::k_bullet_light (pistol, shotgun, chaingun s/m/l) or
///          \ref ProjectileType::k_rail_slug (railgun), and for every weapon whose body is k_none,
///          k_grapple_hook or k_flag (melee, shock lance, protector, marker, grapple, flag throw);
///          true for every weapon whose body is k_ball, k_disc, k_bolt, k_grenade, k_mine or
///          k_mortar_shell (disc and shuriken launchers, impalers incl. ex-tip, grenade launchers,
///          thumper, mortar, ball launcher, every thrown grenade and hover mine)
[[nodiscard]] constexpr bool countsMidair(WeaponType w);

// src/unbound/physics/midair.hpp (new, //src/unbound/physics:types)
/// \brief How a hit reached its target, as the midair rule tells hits apart (developer D1: "only
///   the hit's own cause").
enum class HitDelivery : std::uint8_t {
    k_direct,             ///< the round's own contact with the target (resolveProjectileCollisions)
    k_own_contact_blast,  ///< the blast of a round whose contact with this same target ended it
                          ///< this tick (ProjectileState::struck_agent), dealt to that target
    k_other,              ///< any other blast (surface, terrain, structure, deployable, fuse,
                          ///< lifetime, proximity, round-round, mine, a sticky timer, a bystander
                          ///< of a contact blast), melee, environment, collision
};

/// \brief Whether `body` is in flight for the midair rule: none of `body.grounded`,
///   `body.skiing`, `body.ski_locked` is set.
/// \detail Read on the body step() produced this tick. `grounded` already covers bearing terrain
///   within k_ground_epsilon_mm, a walkable structure or deployable top (`structure_supported`)
///   and a ski layer within k_ski_layer + k_ski_layer_ramp; `skiing` covers the ski field engaged
///   anywhere within k_ski_range; `ski_locked` is the wall lock (the draft's "clamped"). Each flag
///   alone makes the result false. No other field is read: jetting, velocity and
///   `structure_supported` on their own play no part. Pure.
[[nodiscard]] constexpr bool isAirborne(AgentBody const& body);

/// \brief Whether a hit delivered as `delivery` by a round of `weapon`, owned by agent
///   `source_agent` on team `source_team`, on `target` is a midair.
/// \detail True iff all of: `delivery != HitDelivery::k_other`; `weapon::countsMidair(weapon)`;
///   `source_agent != target.agent_id`; the two are not team-mates (`source_team == 0 ||
///   target.team_id == 0 || source_team != target.team_id`, the friendly-fire-off rule of
///   damageLands, applied whatever the session's friendly_fire); `isAirborne(target.body)`.
///   Only target.agent_id, target.team_id and target.body are read (a grapple cord, the spawn
///   hold and the suit play no part). The hit's amount is not an input (the emitters gate on it,
///   see DamageEvent::midair). Pure.
[[nodiscard]] constexpr bool isMidairHit(HitDelivery delivery, weapon::WeaponType weapon,
                                         std::uint64_t source_agent, std::uint8_t source_team,
                                         PlayerState const& target);

// src/unbound/physics/projectile.hpp, in struct ProjectileState (beside bounced_this_tick)
    /// Transient, never serialized: the agent whose capsule this round's own contact ended it on
    /// this tick -- set by resolveProjectileCollisions only where a direct agent hit despawns a
    /// round that neither bounces nor sticks; empty after every other call, which resets it on
    /// every round first. Empty for a proximity detonation, a surface/structure/deployable contact,
    /// a fuse, lifetime or round-round end, an attach and a bounce. Read by stepWorld's blast pass
    /// (HitDelivery::k_own_contact_blast). Optional because the local ego's agent id is 0.
    std::optional<std::uint64_t> struck_agent;

// src/unbound/physics/projectile.hpp, resolveProjectileCollisions \detail gains:
//   "Every round's `struck_agent` is reset first; a direct agent hit that despawns a round which
//   neither bounces nor sticks sets it to that agent's id. The DamageEvent of a direct hit carries
//   `midair = removed > 0 && isMidairHit(k_direct, round's weapon, owner,
//   teamOfAgent(*agents, owner), the hit agent)`."

// src/unbound/physics/events.hpp, appended to struct DamageEvent
    /// \brief Whether this hit is (part of) a midair. Set by resolveProjectileCollisions on a
    ///   direct hit to `amount > 0 && isMidairHit(k_direct, weapon, source_owner, the owner's team
    ///   as teamOfAgent, the target as stepped this tick)`, and by stepWorld's blast pass on a
    ///   round's k_explosion event whose target is the round's `struck_agent` to `amount > 0 &&
    ///   isMidairHit(k_own_contact_blast, ...)` (physics/midair.hpp); false on every other event:
    ///   any other blast's (a surface, fuse, proximity, round-round or mine blast, a bystander of a
    ///   contact blast), melee, environment, collision, a self-hit, a zero-amount event.
    bool midair = false;

// src/unbound/physics/events.hpp, appended to struct DeathEvent
    /// \brief Whether the victim was killed with a midair: the `midair` of the DamageEvent the
    ///   death is attributed from (the last one this tick on the victim with amount > 0, the same
    ///   event `killer`/`cause`/`weapon` come from); false when there is none. So a midair direct
    ///   hit finished by its own contact blast is a midair kill, and a midair direct hit followed
    ///   by another blast (or a crash) that kills is not.
    bool midair = false;

// src/unbound/server/game_server.hpp
//   PlayerStats \detail gains: "`midairs` counts midair contacts, credited to source_owner: +1
//   per DamageEvent of the tick with `midair` and source k_projectile, and +1 per one with
//   `midair` and source k_explosion for which the tick holds no `midair` k_projectile
//   DamageEvent with the same source_owner and target_agent (a contact blast carries the hit
//   alone only when the direct contact dealt nothing)."
//   struct PlayerStats { ...; std::int64_t returns = 0; std::int64_t midairs = 0; };
/// \brief Adds `from` into `into`: kills, deaths, damage_dealt, damage_taken, captures, returns
///   and midairs add; top_speed_mm_s becomes the larger of the two. Pure.
void foldStats(PlayerStats& into, PlayerStats const& from);
//   matchEvents() doc gains: "Every tick, in every mode: one k_kill per DeathEvent of the tick
//   (subject = victim, other = killer, winner_team = teamOf(killer), detail as
//   world/match_event.hpp); value = k_kill_value_midair when the DeathEvent's `midair` is set,
//   otherwise 0."

// src/unbound/world/match_event.hpp
/// \brief `MatchEventData::value` of a k_kill whose fatal hit was a midair (DeathEvent::midair);
///   every other k_kill carries 0.
inline constexpr std::int32_t k_kill_value_midair = 1;
//   field table, k_kill row gains: "value = k_kill_value_midair for a midair kill, else 0"

// src/unbound/net/messages.hpp
//   encodeMatchEvent \detail gains: "Decode also rejects a k_kill whose value is neither 0 nor
//   k_kill_value_midair."

/// \brief What the host tells a shooting joiner about its hits of one tick (see hitConfirmFor).
struct HitConfirmData {
    std::uint64_t target_agent = 0;
    bool midair = false;
    bool operator==(HitConfirmData const&) const = default;
};
/// \brief k_hit_confirm (= 16, server -> the shooting joiner, reliable): type byte, u64
///   target_agent, u8 midair (1 = true, 0 = false); little-endian.
std::vector<std::byte> encodeHitConfirm(HitConfirmData const& data);
/// \brief Inverse of encodeHitConfirm. Throws std::runtime_error on a wrong type tag, on a
///   datagram shorter than 1 + 8 + 1 bytes, or on a midair byte other than 0 or 1. Bytes after the
///   midair byte are ignored.
HitConfirmData decodeHitConfirm(std::vector<std::byte> const& datagram);

// src/unbound/net/game_events.hpp
/// \brief The hit confirmation `agent_id` earns in `events`. A confirmed hit is a DamageEvent
///   with source_owner == agent_id, target_agent != agent_id and amount > 0.
/// \detail nullopt when there is none. Otherwise `midair` = any confirmed hit has `midair` set,
///   and `target_agent` = the target of the first confirmed hit with `midair` set when `midair`,
///   else the target of the first confirmed hit (event order). One per tick however many hits.
///   Pure.
[[nodiscard]] std::optional<HitConfirmData> hitConfirmFor(WorldStepEvents const& events,
                                                          std::uint64_t agent_id);

// src/unbound/server/game_host.hpp, GameHost::tick \detail, first sentence replaced by:
//   "Per joiner with an agent id, after its k_match_event messages: one k_hit_confirm carrying
//   hitConfirmFor(events(), its id) when that is set; then ... (k_damage_taken unchanged)"

// src/unbound/audio/sound_types.hpp, enum class SoundKind: k_hit_midair after k_hit_confirmed
//   ///< the midair confirmation (the ka-tching): plays instead of k_hit_confirmed

// src/unbound/audio/sound_cues.hpp, cueRecipe \detail gains:
//   - k_hit_midair: differs from k_hit_local and k_hit_confirmed; nominal_hz = 1.5 x the
//     k_hit_confirmed nominal_hz; at least one layer with delay_ms == 0 (the "ka") and at least
//     one with delay_ms > 0 (the "tching"); recipeDurationNs greater than k_hit_confirmed's.
//   isPositional: false for k_hit_midair (added to the list). voiceClass: k_hit_midair ->
//   k_feedback (added to "hit duo, k_hurt, k_crash").

// src/unbound/audio/voice_budget.hpp, admitOneShot \detail: "If incoming.kind is k_hit_local,
//   k_hit_confirmed or k_hit_midair and `active` holds a voice of that kind -> k_steal it ..."

// src/unbound/app/sound_feed.hpp
/// \brief A feedback one-shot of `kind` at play_at_ns: origin k_local, no source_id, zero
///   position and velocity, the given epoch. A joined client calls it with k_hit_local when
///   PredictedTick::local_hit. Pure.
/// \pre kind is k_hit_local, k_hit_confirmed or k_hit_midair.
[[nodiscard]] SoundEvent hitSoundEvent(SoundKind kind, std::int64_t play_at_ns,
                                       std::int64_t epoch_ns);

/// \brief The confirmation cue of `confirm`: hitSoundEvent(k_hit_midair, play_at_ns, epoch_ns)
///   when confirm.midair, else hitSoundEvent(k_hit_confirmed, play_at_ns, epoch_ns). A joined
///   client calls it on each k_hit_confirm. Pure.
[[nodiscard]] SoundEvent hitConfirmSoundEvent(HitConfirmData const& confirm,
                                              std::int64_t play_at_ns, std::int64_t epoch_ns);

/// \brief The authoritative duo (local detection and confirmation are the same fact here): when
///   hitConfirmFor(events, local_agent) is set, {hitSoundEvent(k_hit_local, now_ns, epoch_ns),
///   hitConfirmSoundEvent(that confirmation, now_ns, epoch_ns)}; empty otherwise. Pure.
[[nodiscard]] std::vector<SoundEvent> authoritativeHitSounds(WorldStepEvents const& events,
                                                             std::uint64_t local_agent,
                                                             std::int64_t now_ns,
                                                             std::int64_t epoch_ns);

// src/unbound/ui/event_log.hpp, eventLogLineFor \detail, k_kill "otherwise" item becomes:
//   - k_kill, otherwise: segments [other][verb][subject][" with "][weapon] with verb
//     " midaired " when event.value == k_kill_value_midair and " killed " for any other value,
//     concatenating to "[other] midaired|killed [subject] with {killWeaponName(detail)}"; tint and
//     tone as before. The "k-ed out" and "rammed" lines ignore `value`.
```

## Acceptance criteria

1. **Weapon rule.** For every `WeaponType` below `k_count`, `weapon::countsMidair(w)` equals `weapon::describe(weapon::projectile(w)).midair`.
   - False for every weapon whose body is `k_bullet_light` or `k_rail_slug` (all sizes).
   - True for every weapon whose body is `k_ball`, `k_disc`, `k_bolt`, `k_grenade`, `k_mine` or `k_mortar_shell`.
   - False for `k_none`, `k_grapple_hook` and `k_flag` bodies.
   - No weapon enumerator is spelled in the rule.
2. **`isAirborne`** is true only when all of `grounded`, `skiing`, `ski_locked` are false; each one set alone makes it false. Jetting, velocity and `structure_supported` alone do not change the result.
3. **`isMidairHit`** is true exactly on the conjunction its Doxygen states, and each failing conjunct alone makes it false. A target with a grapple cord attached and otherwise passing is a midair (D5).
4. **Direct hit, through `stepWorld`.** A direct hit by any disc launcher size (s, m, l) on an airborne opponent of each suit (light, medium, heavy) emits a `k_projectile` `DamageEvent` with `amount > 0` and `midair == true`.
   - The same round's blast event on that same target is also `midair == true`.
   - The blast event on a second airborne opponent caught in the same blast is `midair == false`.
   - The same shot with the target grounded, skiing or wall-locked gives `midair == false` on both events.
   - A grapple-tethered airborne target gives `midair == true`.
5. **Excluded weapons and owners.** A chaingun (s, m, l), pistol, shotgun or railgun hit on the same airborne target gives `midair == false`, and so do a self-hit and a team-mate hit with `friendly_fire = true`.
6. **No juggling (D1).** A blast caught in the air never sets `midair`, for each disc size and each suit as target, when it was triggered by:
   - a disc's ground contact next to the target;
   - its structure or deployable contact;
   - its 5 s lifetime (or fuse);
   - a bouncy grenade's proximity detonation;
   - a round-round contact;
   - a mine.
7. **Splash-launched target (D1).** A target launched by such a ground splash and then hit directly while airborne gives `midair == true` on the direct event.
8. **`struck_agent`** is set on exactly the rounds that a direct agent contact despawns without bouncing or sticking, to that agent's id. It is empty on every other round after `resolveProjectileCollisions`, including a round that carried a stale value into the call.
9. **Kills.** `DeathEvent::midair` equals the attributed event's `midair`:
   - true for a lethal midair direct hit and for a midair direct hit finished by its own contact blast;
   - false for a lethal ground splash on an airborne target, for a midair direct hit followed in the same tick by a lethal blast of another round, and for a self-kill.
10. **Sim output unchanged.** The serialized `WorldState` that `stepWorld` returns is unchanged by this plan: `k_kernel_identity_hash` and `replay_test` pass unmodified, and `k_snapshot_format_version` stays 61.
11. **Stats.** `GameServer::stats()[shooter].midairs` grows by exactly 1 per midair contact: a direct midair hit plus its own contact blast counts 1. It grows by nothing for other hits, including a ground splash on an airborne target. `foldStats` adds `midairs`.
12. **Kill event.** `GameServer::matchEvents()` holds a `k_kill` with `value == k_kill_value_midair` for a midair kill and `value == 0` for every other kill. `decodeMatchEvent(encodeMatchEvent(e)) == e` for both values, and decode throws on a `k_kill` with any other value.
13. **Kill line.** `eventLogLineFor` gives `"<killer> midaired <victim> with <weapon>"` for a k_kill with `value == k_kill_value_midair` and the unchanged "killed" line otherwise. The "k-ed out" and "rammed" lines are unchanged whatever `value` is.
14. **Hit confirmation.**
    - `decodeHitConfirm(encodeHitConfirm(d)) == d` for both midair values; decode throws on a wrong tag, on truncation and on a midair byte > 1.
    - `hitConfirmFor` follows its Doxygen.
    - `GameHost` sends a joiner exactly one `k_hit_confirm` per tick in which it has a confirmed hit, with `midair` set when any of them was a midair. A shooter whose only damage was to itself gets none.
15. **Cue.** `cueRecipe` for `k_hit_midair` meets its stated relations. `isPositional` is false and `voiceClass` is `k_feedback` for `k_hit_midair`, and `admitOneShot` treats it as monophonic.
16. **Sound mapping.**
    - `authoritativeHitSounds` returns `{k_hit_local, k_hit_midair}` on a tick with a midair confirmed hit, `{k_hit_local, k_hit_confirmed}` on a tick with only other confirmed hits (a ground splash included), and nothing otherwise.
    - The joined client plays `hitConfirmSoundEvent(decodeHitConfirm(...))` on each `k_hit_confirm`.
    - The predicted `k_hit_local` path is unchanged.
17. **Checks.** `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass, and `tools/run_tests.sh` is green.
18. **No stats wire change.** `ScoreEntryData`, `k_stats`, `PlayerScore`, `ScoreRow` and the scoreboard columns are unchanged (D4).

## Test contract

Written from the headers alone. Name relations, not tuning literals. Do not test:
- layer values, frequencies other than the stated 1.5x relation, the ring delay or recipe gains;
- which bodies get `midair` beyond the classes AC1 names (test through `countsMidair` over all weapons, grouped by `weapon::projectile`).

- **`weapon::countsMidair`** (common `:weapon_test` or a new test beside it). For every `WeaponType` below `k_count` it equals `describe(projectile(w)).midair`. Classes: bullet bodies (false), rail slug (false), lead-worthy bodies (true), non-agent bodies (false). Boundary: `k_none`.
- **`isAirborne`** (new `//src/unbound/physics:midair_test`).
  - All three flags false gives true.
  - Each of `grounded`, `skiing` and `ski_locked` alone gives false; all three set gives false.
  - With all three false, `jetting = true`, a non-zero velocity, or `structure_supported` alone still gives true.
- **`isMidairHit`**. Start from a passing case (`k_direct`, a disc weapon, source 1 on team 0, target agent 2 on team 0, airborne) and flip one conjunct at a time:
  - `k_own_contact_blast` stays true; `k_other` gives false;
  - a chaingun and the railgun give false;
  - `source_agent == target.agent_id` gives false;
  - teams (1, 1) give false; (1, 2), (0, 1) and (1, 0) give true;
  - a grounded target gives false;
  - a target with `grapple.target != k_none`, with `vitals.spawn_hold_remaining_ns > 0`, or of another suit stays true.
  There is no precondition.
- **`resolveProjectileCollisions` and `struck_agent`** (physics, existing projectile test fixtures). Classes:
  - a non-sticky impact round (disc, plain bolt) hitting an agent: set to its id;
  - an unarmed round bouncing off an agent: empty;
  - a sticky round attaching: empty;
  - a bouncy grenade's proximity detonation near an agent: empty;
  - a round despawning on terrain or a structure in the same call with no agent hit: empty;
  - a round-round contact: empty;
  - no contact: empty;
  - a round entering with a stale `struck_agent`: empty after the call.
  Also the direct `DamageEvent::midair` per the AC4/AC5 classes.
- **`DamageEvent::midair` and `DeathEvent::midair`** (physics, through `stepWorld` with `events_out`; flat-map fixtures from `testing/`):
  - **contact.** A disc round placed in flight toward an airborne target, for each suit and each disc size: the direct event and the contact blast's event on the target are midair; the blast's event on a second airborne agent in range is not.
  - **not airborne.** The same with the target grounded, skiing (ski held within range) or wall-locked: no midair.
  - **grapple.** The same with the target grapple-tethered and airborne: midair.
  - **juggling (AC6).** A disc striking the ground under an airborne target, a disc reaching its lifetime next to one, a bouncy grenade's proximity blast and a round-round blast all give a `k_explosion` event on the airborne target with `midair == false`. A mine blast does too.
  - **launched.** A target lifted by a ground splash and then struck directly a few ticks later, while airborne: the direct event is midair.
  - **other weapons and owners.** Chaingun and railgun rounds, a self-hit after the owner grace, and a team-mate with `friendly_fire = true`: no midair.
  - **kills (AC9).** Each kill case gives the stated `DeathEvent::midair`.
  - **purity.** The returned `WorldState` equals the same step run with `events_out == nullptr`.
- **`PlayerStats`/`foldStats` and `GameServer::tick`/`matchEvents()`/`stats()`** (server).
  - A direct midair plus its own contact blast gives `midairs` +1. A ground splash on an airborne target gives +0.
  - Two shooters each landing a midair on one target in one tick: +1 each.
  - `foldStats` adds `midairs`.
  - The `k_kill` value per AC12; a self-kill carries 0.
- **`encodeMatchEvent`/`decodeMatchEvent`** (net). Round-trip a k_kill with value 0 and with `k_kill_value_midair`. Throws on a k_kill with value 2 or -1. A non-kill kind with value 2 still decodes.
- **`encodeHitConfirm`/`decodeHitConfirm`**. Round-trip both midair values and an id with its high bits set. Throws on a wrong tag, on 9 bytes and on a midair byte of 2. Trailing bytes are ignored.
- **`hitConfirmFor`** (net `game_events_test`).
  - No damage gives nullopt.
  - Only a self-hit, only a zero-amount hit, or only hits by another owner give nullopt.
  - One plain hit gives {target, false}.
  - A plain hit then a midair one on another target gives {the midair target, true}; midair then plain gives {the midair target, true}.
  - Two plain hits give the first target.
- **`GameHost::tick`** (server `game_host_test`, loopback joiner as in the existing hit-confirm test). The joiner's midair hit gives one `k_hit_confirm` with `midair == true`. A plain hit and a ground splash on an airborne bot each give one with `midair == false`.
- **`cueRecipe`/`isPositional`/`voiceClass`/`admitOneShot`** (audio). Check the Doxygen relations and the general cue invariants. An incoming `k_hit_midair` steals an active `k_hit_midair` and never steals a `k_hit_confirmed`.
- **`hitConfirmSoundEvent`, `authoritativeHitSounds`, `hitSoundEvent`** (app `sound_feed_test`). The mapping per AC16: the kinds, origin `k_local`, no source, and the given play_at and epoch.
- **`eventLogLineFor`** (ui `event_log_test`). The midaired and killed lines, segment by segment. Collision and environment details, and a suicide with value `k_kill_value_midair`, give the unchanged lines.
- **Smoke** (server package, through `GameServer` as the local and host paths use it).
  - Setup: `GameServer(map, WorldState initial, ...)` on a flat map. Shooter A (medium suit, disc launcher M) stands on the ground. Target B (light suit, low armor so one disc kills) is 5 m above the ground with zero velocity. Both are on team 0, and one disc owned by A is in flight toward B's centre.
  - `tick()` until B dies, then assert:
    - `events()` holds a midair k_projectile `DamageEvent` from A on B;
    - `matchEvents()` holds the k_kill with `value == k_kill_value_midair`;
    - `stats().at(A).midairs == 1`;
    - `eventLogLineFor` of that event concatenates to "<A's name> midaired <B's name> with <the disc's display name>";
    - `authoritativeHitSounds(events(), A, ...)` on the hit tick yields `{k_hit_local, k_hit_midair}`.
  - Repeat twice more. With B standing, and with B airborne but the disc aimed at the ground below B, close enough that only its blast reaches B (inside `explosionRadius` of the disc's row), the run must give: no midair, value 0, `midairs` 0, "killed", and `{k_hit_local, k_hit_confirmed}`.
- **Existing suites the coder rewrites** to follow the API change, listed in the handover for the tester's audit: `net/messages_test.cc`, `net/reliable_stream_test.cc` (uses `encodeHitConfirm` as a generic payload), `server/game_host_test.cc`, `app/sound_feed_test.cc`, `app/session_feed_test.cc` and `replay/recorder_test.cc`, wherever they call `encodeHitConfirm`/`decodeHitConfirm`.

## Playtest steps

Settings for all:
- `bazel build //...`;
- server config `map_path = maps/rolling_hills.fpsmap`, `game_mode = roam`, `bots = 2`, `friendly_fire = 0`;
- loadout: medium suit with disc launcher M, chaingun M and the railgun in the arm slot;
- graphics `window_width = 1920`, `window_height = 1080`, `master_volume_percent` at its default;
- headphones.

1. **Juggle, local.** `./play`, walk to a standing bot.
   - Fire a disc at the ground at its feet so the blast lifts it. Correct: thump and the familiar pling (the splash hurt it), no ka-tching.
   - While it flies, fire a second disc at the ground right under it. Correct: again pling, no ka-tching.
   - Then hit it directly while it is still in the air. Correct: thump and a clearly different bright "ka-tching" (a click, then a ring), no pling.
   - A direct disc on the bot while it stands: pling. The chaingun and the railgun on a flying bot: pling only.
   - Wrong: a ka-tching on a ground splash, on a standing or ski-hovering target, or on a chaingun or railgun hit; a pling and a ka-tching together; the ka-tching coming from a direction (it must be centred).
   - Over-corrected: the ka-tching so loud or long that it masks the next shot or the hurt cue.
2. **Kill line.** As in 1, kill a flying bot with a direct disc, or with the blast of a disc that struck it directly.
   - Correct: "guy midaired bot_light with Disc Launcher M", names in their colours, the weapon tinted like a disc.
   - A ground splash that kills a flying bot reads "killed". A kill of a standing bot reads "killed". Falling to death still reads "k-ed out".
   - Repeat at `window_width = 1280`, `window_height = 720`: the midaired line fits as the killed line does. The right-edge clip of very long lines is pre-existing (ISSUES "Event-log leftovers" (a)), not this plan's.
3. **Joined client with ping.** `./play --host` with the settings above, and a second instance `./play --connect 127.0.0.1` (or another machine at 50-150 ms ping) with the same loadout. The joiner jets up 5-10 m.
   - Host hits the jetting joiner with a direct disc: thump and ka-tching at once.
   - Joiner hits a juggled bot directly: thump at once, ka-tching one round trip later instead of the pling. A prediction the host rejects gives a lone thump.
   - The joiner's feed shows the midaired line for its own and the host's midair kills.
   - Wrong: a ka-tching on the joiner when the host saw the target on the ground, or a pling for a midair the host confirmed.
4. **Not airborne, and grappled.**
   - The joiner skis down a slope (ski held, within half a metre of the ground) and the host hits it with a direct disc: pling.
   - The joiner wall-locks on a structure wall (ski + side key toward the face) and is hit: pling.
   - The joiner swings on a grapple cord in the air and is hit directly: ka-tching (D5).
5. **Team-mates.** `game_mode = tdm`, `friendly_fire = 1`, the joiner on the host's team and jetting. A direct disc on it gives the plain duo, never a ka-tching, and a kill reads "killed".
6. **Replay.** Record a session with a midair kill (`record_replays = 1`), then `./play --replay replays/<file>`. The feed line reads "midaired" in playback and in the kill-cam. No hit cues play in replay (unchanged).

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own unless it says otherwise. Steps 1-5 can land as separate commits in order; step 6 is one commit.

1. **Common data**: the `projectile_description.hpp` field, the `projectiles.hpp` rows and `countsMidair` in `weapons.hpp`. Builds alone.
2. **Physics**:
   - `physics/midair.hpp` and its `:types` `hdrs` entry;
   - `ProjectileState::struck_agent` and the `resolveProjectileCollisions` doc;
   - the `events.hpp` fields;
   - the `projectile.cpp` reset, mark and set (include `midair.hpp`);
   - in `world_step.cpp`, the blast marking and the death flag.
   Builds alone: the new fields default to empty or false for every consumer, and `sync/serialization` is untouched, so the kernel hash is unchanged.
3. **Server, match event and decoder**:
   - `world/match_event.hpp` constant and doc;
   - in `game_server.hpp/.cpp`, the stats rule, the fold, the kill value and the docs;
   - in `messages.cpp`, the `decodeMatchEvent` validation and the `encodeMatchEvent` doc.
   Builds alone.
4. **Kill feed**: `ui/event_log.hpp`. Needs the constant from step 3.
5. **Audio**: `SoundKind::k_hit_midair`, `hitMidairRecipe`, the `cueRecipe` case, `isPositional`, `voiceClass`, `isMonophonic` and the header docs. Builds alone.
6. **Hit-confirm wire and producers**, in one commit (the codec signature change breaks every caller at once):
   - `HitConfirmData` and its codec in `messages.hpp/.cpp`;
   - `hitConfirmFor` in `game_events.hpp/.cpp`;
   - `game_host.cpp/.hpp`;
   - in `sound_feed.hpp/.cpp`, `hitConfirmSoundEvent`, `authoritativeHitSounds` and the `hitSoundEvent` `\pre`;
   - the `session.cpp` client case;
   - the `session.hpp` and `main.cpp` prose;
   - the existing tests listed in the test contract.
7. **Tester**, from the headers.

**Parallel work**: this plan is disjoint from every ready plan on 39ecb13 (arm-actions, armor-refit, body-flow, carrier-pairs, held-arm-reach, high-base-short-arm, link-mesh, sidearm-snap, weapon-handover: animation, modelling and render).
- It conflicts with any later plan that edits `resolveProjectileCollisions`, the blast pass or death attribution in `world_step.cpp`, `ProjectileState`, `net/messages`, `GameHost::tick`'s per-joiner block, `app/sound_feed`, or the client receive switch in `session.cpp`.
- Backlog `NEXT--2--revisit-event-handling.md` will rework the event taxonomy and should keep `DamageEvent::midair`, `DeathEvent::midair` and the struck-agent trigger.

## Open questions

None.

## Out of scope / follow-ups

- The extended scoreboard (backlog `housekeeping.md`), with the midair count, hang time and the height of the best midair.
- A midair hit-marker variant; a "MIDAIR" announcer cue or banner.
- Spectators hearing the followed player's confirmations.
- Replay playback of hit cues: client recordings store `k_hit_confirm`, but playback ignores it.
- The kill-cam label naming the verb.
- A `--match` scene-viewer line for "midaired".

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
