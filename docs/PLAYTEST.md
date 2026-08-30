# Playtest checklist

What a human must confirm, and how. Everything here landed with unit tests
green but touches something tests cannot see — feel, layout, or two real
machines on a real link. Written to be worked through top to bottom without
reading any other document.

Setup unless a step says otherwise: build with `bazel build //...`, materialize
the maps with `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`,
and run from the repo root. Server settings live in `configs/default.server.cfg`
(restart to apply; the `--configure` browser panel edits the same file).

Report anything that fails with the step number and what you saw instead.

---

## A. Known broken — do NOT re-report

These are open, root-caused-or-tabled, and already written up in ISSUES.md.
Seeing them is expected; they are not new findings.

- **A1.** ~~The join funnel is bypassed.~~ **FIXED 2026-08-10** — root-caused
  to `DuelSpawnIntent` replaying a placeholder spawn. Now a §M check, not a
  known-broken item.
- **A2. Spectating on the 2D backend has no camera.** No fly, no follow — the
  side camera parks at the last live ego position. Run the 3D backend to
  spectate.
- **A3. Bots do not act.** They stand where they land: no AI, no fire input.

---

## C. Spawn zones and the 2 m separation rule

All three maps now author zones; `rolling_hills` and `cave` had none before.
These are also the **first polygon-shaped zones** any shipped map uses, so the
overlay's polygon path is being exercised for the first time.

6. **testbed — circles sized per side.** `map_path` to `testbed`,
   `game_mode = duel`, `./play --host`. Expect **three large circles west**
   (team 1, 10.5 m) or **two east** (team 2, 7.3 m) depending on your team —
   the halves are deliberately not symmetric, because the solid wall leaves the
   east side a much narrower strip.
7. **rolling_hills — two squares.** Switch `map_path` to the rolling_hills map.
   Expect one **square** zone in the northern band and one in the southern,
   each 320 m across. Confirm the overlay draws a clean square with no missing
   or inverted triangles.
8. **cave — two triangles.** Switch to `cave`. Expect a **triangular** zone in
   the NW and one in the SE. **Walk into each one and confirm the ground is
   actually walkable floor** — they were fitted to the cave's rim radius by
   reading the generator, never by walking them. Standing inside rock is a
   real failure here, worth reporting immediately.
9. **Both backends draw the polygons.** Repeat 7 and 8 with `render_mode = 2d`
   and `render_mode = 3d`. The zone shapes must be recognisable in both.
10. **2 m minimum separation.** Two players (a host and a joiner, see N) both
    pick the *same* spawn point in the same zone. Expect them to appear at
    least ~2 m apart, never on top of each other. Repeat with both spawning
    onto a spot where a third body is already standing.

## D. Duel actually being playable

The headless test covers the mechanism; this covers it with real people.

11. **A camper cannot lock you in a respawn loop.** In `duel`, have the winner
    stand still **on the loser's spawn zone** and keep firing. Expect the loser
    to respawn clear of him — pushed to the far side of the zone if need be —
    and the round to proceed. This is the loop you hit: spawn separation used
    to be 2 m while splash radii are 3-6 m, so a stationary player killed each
    respawn without aiming. Worth trying with the mortar (6 m, the widest).
12. **Two players, both get bodies.** `game_mode = duel`, `bots = 0`. Host on
    one machine, join from another. Both walk team → loadout → spawn. Expect
    **both** to end up with a body and the round to go live. (Before this fix
    the second player never got one and warmup never ended.)
13. **A promotion spawns the promoted player.** With a third player queued,
    let a round end. Expect the promoted challenger to receive a body at the
    spot it last picked — not at the map origin, and not with a suit it did
    not choose.
14. **A queued spectator is not teleported.** A player already standing when
    the ladder promotes it must not be moved or re-suited at that moment.

## H. The Tab scoreboard

35. **A block per team.** Hold Tab in a teamed mode (`game_mode = duel` or
    `tdm`). Expect one bordered box per team, stacked: a team-coloured name
    row, a header row, a row per player, then a total row.
36. **Columns line up across blocks.** Even though each block has its own
    border, every block's columns must sit at the same X positions — that is
    the whole reason they share one underlying table.
37. **Teamless renders as one block.** Hold Tab in `roam`. Expect exactly one
    bordered block with no team-name row — header, players, total.
38. **Totals are that block's own.** Check a total row equals the sum of the
    player rows directly above it in the same block, not the other team's.
    Note `top m/s` is **known wrong** — it currently sums, and the user has
    decided it should be the MAX of the team's players (PLAN-scoreboard.md §2).
    Not worth re-reporting until that lands.
39. **Spacing and legibility.** Blocks should not visually merge into one
    another, and each border should read as its team's colour without washing
    out against the HUD. If the gap looks cramped or too loose, say so — it is
    a single constant.
40. **The always-on HUD is unchanged** — match banners and the rest of the HUD
    share this file but were not touched.

## I. The spawn shell

41. **Your own countdown.** Confirm a spawn and watch. Expect a translucent
    capsule of **your** suit's shape standing at the point, enclosed by a
    larger translucent bubble with clear daylight around the capsule on every
    side. **Wrong:** the capsule touching or poking through the bubble wall, or
    the bubble being the same size whichever suit you picked — light, medium
    and heavy bubbles must visibly differ. **Over-corrected:** so tight it
    barely clears the capsule, or so large it reads again as a separate
    floating ball.
42. **Watching someone else spawn.** Same enclosed look, sized to *their* suit
    — a heavy-suited peer's bubble should be visibly bigger than a light one's.
43. **Camera inside a shell.** Walk your own live body into a peer's countdown
    bubble. Expect a soft coloured haze filling the view in that direction.
    **Wrong** is the old bug: the shell renders as nothing at all and the world
    looks unaffected. It reading a little denser from inside than outside is
    expected, not a defect.
44. **Other translucent effects unchanged.** Explosions, projectile trails and
    shield shells still use the original pipelines — confirm they look as
    before.

## J. Third-person camera arm

45. **Hill test** (rolling_hills). Stand at a hill's base in third-person or
    side/chase view, zoom out toward max distance, and move so a ridge sits
    between you and the camera. **Correct:** the camera pulls in smoothly as
    the hill blocks it, keeping your character visible, and eases back out once
    clear. **Still clipping:** the view goes black/underground, or terrain
    slices through your model. **Over-corrected:** it snaps very close on a
    minor bump, or visibly jitters in and out while you hold a constant
    distance from a slope.
46. **Cave test** (cave map). Go third-person near a low ceiling or a shaft
    wall. **Correct:** the camera stays under the ceiling and on your side of
    the wall, never inside rock — this is the whole reason the probe is
    volume-aware rather than terrain-only. **Still clipping** here means the
    layer-above-0 geometry is not being caught, which is the point of the fix.
    In a tight tunnel it clamping to about a metre is expected; flipping to the
    far side of your character is not.
47. **No stutter on dolly.** Wheel in and out quickly near a wall or hill. The
    stopping distance should change smoothly, not in visible jumps.

## K. The funnel, and clicks that used to fire

48. ~~**`--host` lands you in the funnel.**~~ **CONFIRMED FIXED 2026-08-10.**
    Re-check only if something in the spawn path changes.
49. **A team pick alone does not spawn you.** In local play, pick a team and
    stop. Expect to stay bodiless on the picker with the loadout step owed —
    previously this spawned you immediately.
50. **Walking the whole funnel works.** Team → loadout → spawn point → confirm.
    Expect a body only at the end.
51. **Spectate keeps you bodiless.** Press F8 from the picker. Expect no body:
    you should not be able to fly around and shoot. (Weapon-switch was already
    blocked; that was the clue that led to the fix.)
52. **Clicking the map no longer fires.** On the spawn screen, click to place a
    point and to set direction. Expect **no shot** — no muzzle sound, no
    projectile, no cooldown consumed. Check during the spawn countdown too: the
    3D preview owns the frame there and the app still reads as "playing"
    internally, so it is the case most likely to have been missed.
53. **Firing still works in play.** Once spawned, confirm normal firing,
    movement, jump/ski/jet are all unaffected — the gate that blocks input on
    the picker must not leak into play.

## L. Remote combat after the six event-stream fixes

The fourth (the client's event ack was untagged, so the host re-sent the same
oldest 256 events forever and the client stopped receiving new ones) landed
**after** the 2026-08-10 evening session that reported the first three were not
enough. Steps 59-61 are the ones that specifically exercise it; do them on a
**real joined client**, not local play. Step 62 covers a fifth, unrelated fix
found the same way: a spectator's render clock was frozen at tick 0, which
alone killed both projectile trails and every explosion for a watcher. Steps
64 and 65 cover the two causes found last, one per half of the original report:
your OWN rounds racing ahead (a lean snapshot advancing them twice) and REMOTE
blasts stuttering or missing entirely (explosions fed at the 5 Hz full-snapshot
tier instead of from the event stream).

55. **Spectate from the very first screen** — pick spectate without ever
    choosing a spawn, with two live humans shooting. Expect to see their shots
    **and** explosions. This exact case received no event batches at all
    before.
56. **Survive several respawns.** Join, spawn, die, respawn, die again — at
    least twice. Expect remote shots to stay smooth through and after every
    respawn. Previously the event stream died silently at the first respawn and
    never recovered for the rest of the session, so a short test would have
    missed it.
57. **Watch one remote explosion for a few seconds.** It must stay visible
    continuously, not blink on and off.
58. **Play a long session** (several minutes, several respawns) and confirm
    remote projectile visibility never permanently drops out.
59. **Hold the chaingun down.** As a joiner, watch another player fire the
    chaingun continuously for **at least 15 seconds** without stopping (the
    host's batch cap is 256 events; a chaingun passes it in a few seconds).
    Correct: their rounds keep appearing for as long as they fire. Wrong (the
    old behaviour): rounds arrive normally at first and then stop entirely —
    and never resume, even after they stop and re-fire. Over-corrected /
    different bug: rounds appear but visibly lag further and further behind the
    shooter.
60. **Then keep playing for another minute.** The stream must not recover-and-
    die in cycles: once it stops, the old bug never came back on its own, so a
    dropout that heals itself is a *different* fault and worth reporting as
    such.
61. **Watch for a spontaneous rejoin.** Under the old bug an ack whose sequence
    number happened to end in the right byte was misread as a fresh Hello,
    which rebuilt the client mid-session. Symptoms to report: a sudden hitch
    plus your view resetting, a duplicate join message in chat, or being sent
    back through the spawn funnel while alive.
62. **Spectate and watch the streaks, not just the rounds** (a separate fix:
    a spectator's render clock was frozen, so both feeds below died from one
    cause). As a pure spectator, per step 55, a remote round must leave a
    *trail* behind it, and each explosion must appear and fade over its full
    life rather than never appearing at all. If only one of the two is still
    missing, say which — that would mean the clock is fine and the remaining
    fault is in that one feed.

63. **Watch the chat log for lines nobody typed.** Same joined session as
    59-61, with chat open long enough to read it (the empty lines appeared
    early, within the first hundred-odd events). Correct: the log shows only
    lines a human actually sent. Wrong (the old behaviour): one or two **blank
    lines attributed to a player** appear unprompted, early in the session —
    the same untagged-ack fault as 59-61, since an ack whose sequence number
    ended in byte 26 was dispatched as a chat message and decoded to empty
    text. The server now also refuses an empty line outright, so seeing one at
    all would mean *both* the transport fix and that guard failed — report it
    with what the sender's name was.

64. **Watch your OWN rounds, as a joiner** (the lean-apply double-advance fix,
    2026-08-12). Fire a disc or a mortar and follow one the whole way. Correct:
    a single smooth arc from the muzzle to its impact. Wrong (the behaviour just
    fixed): it repeatedly races ahead of where it should be — about five times a
    second, since that is the full-snapshot rate — and then visibly snaps back;
    the jump is the size of your prediction lead, so it gets worse the higher
    your ping. Over-corrected: your own round now lags behind the crosshair, or
    appears to start late instead of at the muzzle.

65. **Watch REMOTE explosions, as a joiner** (the explosion-feed fix,
    2026-08-12). Distinct from step 57, which only asked whether one stays
    visible: this is about its *timing*. Stand where you can see another player
    land several splash rounds — mortar or disc, a handful in a row — and watch
    the blasts themselves. Correct: every single detonation produces a blast
    that appears at the moment of impact and fades smoothly over its own short
    life. Wrong (the behaviour just fixed): blasts stutter — a blast freezes
    part-way through its fade and then jumps forward, roughly five times a
    second — and some detonations produce **no blast at all** (any explosion
    whose whole life fell between two full snapshots was simply never drawn, so
    a fast weapon loses more of them than a slow one). Over-corrected: a blast
    lingers far too long, plays twice, or you see a second blast for a round
    you fired yourself.

66. **Watch YOUR OWN explosions, as a joiner** (a side effect of the same
    explosion-feed fix, not a seventh bug). The feed is deliberately **not**
    owner-filtered and the render path overwrites explosions wholesale, so a
    joined client no longer draws its own blast from prediction -- it waits for
    the server's `k_explosion` event like everyone else's. Fire a mortar or a
    disc at a wall a few metres away and watch the moment of impact. Correct:
    the blast still reads as instant, or lags impact by no more than your ping.
    Wrong: a clear gap between the round visibly hitting and the blast
    appearing -- worse the higher your ping -- or the round vanishing at impact
    with the blast arriving noticeably afterwards. If it reads wrong, say what
    your ping was: the fix is to predict own explosions locally and let the
    event dedupe them, which is real work nobody has scoped.

## M. Graphics and feel carried over from earlier work

14. **Omni-ski energy phases**: the energy-fed edge hold (a grind
    self-terminates at 0 energy; a heavy downward attach sinks then levels),
    the speed-scaled rate-capped carve (a fast wall-dive levels within a sane
    distance; ground carving still costs speed to turn hard), the jet-gated
    active hold (attached + ski + jet holds height and costs energy; ski alone
    does not), and edge-balancing atop rails/copings still working after it.
15. **NW speed park**: top speed reached by ramp end; each wall angle and both
    pipe runs (including outside/top-of-pipe riding and the rotating-gap 270°
    segments) attachable from a run.
16. **Compiled rolling-hills feel**: the shipped map now comes from the PNG
    source rather than the old generator (normals differ up to ~2.3°) —
    confirm ski feel is unchanged.
17. **In-game config menu** (Escape): live rebinds, sensitivity, identity.
18. **Correction smoothing** on a jittery link, and remote-entity
    interpolation + own-shot prediction feel.

## N. Two real machines

The transport only became LAN-capable after the INADDR_ANY fix; earlier
"two-machine" tests were same-host, so this whole section is genuinely
unconfirmed.

19. **Prediction-buffer netcode** (needs a real `--host` + `--connect` pair,
    not simulated ping): agents glide sub-tick in both render paths with no
    capsule/nameplate/effect decoupling; remote projectiles render at full rate
    with correct trajectories and endings (no ghosts, no double own-shots); own
    predicted shots do not flicker between lean and full snapshots; every
    remote shot and blast produces a sound (~RTT delay is inherent, not a bug);
    reconnect/rejoin still converges.
20. **Chat**: Y/U open the field with mouselook released and nothing leaking
    into movement or firing; Enter sends; Escape cancels without sending; lines
    fade at a readable pace; a team line never reaches the other team; a
    spectator still sees all-chat.
21. **Multi-joiner hosting** with `max_players` enforced at admission, against
    real strangers on a real link.
54. **Join and reconnect still work over a real link.** The UDP transport now
    requires an address-bound admission token, handled entirely inside the
    transport with one extra round trip absorbed by the existing Hello retry.
    It is unit-tested, but confirm on real machines that a first join, a
    reconnect after dropping out, and a rejoin after the host restarts all
    still succeed. A silent failure to join is the symptom to watch for.
