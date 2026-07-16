# Known issues & smaller TODOs

Open, self-contained items — safe to hand to a cheap agent or pick off between
larger work. Closed items are not kept here (see git history). "Next big thing"
lives in [TARGET.md](TARGET.md)'s feature horizon, not here.

## Correctness / robustness

- **Forged-Hello session hijack.** `UdpChannel` only lets a `Hello`-typed
  datagram (re)latch the served peer, but a *forged* Hello from a third party
  can still displace it. Full fix: a per-session token carried in every
  datagram, checked server-side.
- **Zero-armor invincibility.** Exactly 0 armor reads as alive-but-unkillable (a
  `<= 0` vs `< 0` threshold error). Deferred until after the mp-units Vec3
  migration to avoid churn; low player impact.
- **Remote-shooter round density (display only).** A *remote* projectile whose
  whole life fits between two 20 Hz snapshots never appears on screen. Server
  physics/damage are complete; this is a sampling artifact. Fix later via a
  higher snapshot rate or a fire-event stream (the same stream stats/sounds
  want).

## Netcode polish (deferred, non-blocking)

- **Sub-tick fire offsets** for hit-registration: carry a sub-tick time offset
  inside the fire input. Needs a wire-layout change; do when hit-reg matters
  competitively. (Also closes the residue where several click cycles inside one
  tick collapse to one.)
- **Steer the client lead by the server's late-input counter** in addition to
  measured RTT.

## Stats / scoreboard (mostly done)

- **Server-browser stats summary** — the last unbuilt piece: fold a
  top-players / summary line into `k_server_info` so the Play tab shows more
  than the player count. (Accumulation, `k_stats` broadcast, and the Tab
  scoreboard overlay are done.)
- **`GameServer::m_stats` is never pruned** — kept for all ids ever seen. Bound
  it if a dedicated server runs very long with many reconnects.
- Bots appear on the scoreboard (they have ids and take/deal damage); filter
  them out if that's unwanted.
- **Dead bots show as "agent N" on the scoreboard.** Name resolution scans the
  live `bots` vector for the suit; once a bot is killed and pruned it's gone, so
  its stats row loses the `bot_<suit>` name. Fix: remember suit-per-id (or put
  bot names in the roster). Deferred.

## Sound (foundation in place)

- **Kill/death sounds** not wired yet — add from the sim event stream
  (`WorldStepEvents.deaths`, which has attribution) rather than world-diffing.
- Sounds are **synthesized tones**, not samples; swap for asset-based audio
  when sound design starts. No spatialization/volume-by-distance yet.
- **Look-ahead lead not wired** — every sound plays at `play_at_ns = now`, so
  impacts still sound as they land, not queued a few ticks early. The `SoundMixer`
  + `play_at_ns` scheduling are in (overlap mixing + no burst-drop done); the
  `m`-ahead producer (Phase 1b) fills the lead, after the small–small collision
  cut. See [PLAN-prediction-buffer.md](PLAN-prediction-buffer.md).

## Backlog — user-requested, unscheduled (2026-07-17)

- **Re-clamping drags all agents onto the ego's new plane** (observed
  2026-07-18: Z-toggle third→side teleports bots sideways onto the new
  slice). Partially by design — a clamped session has ONE plane for every
  agent (the networked model), and respawn always rebuilt bots onto the
  picked slice — but the live mid-round drag reads wrong. Candidate fix:
  **per-agent clamp planes** (session stores clamped-or-not; each agent
  clamps to its own plane), which also generalizes Phase 4's server clamp.
  Needs a design decision before implementing (interacts with
  PLAN-first-person Phase 4).

- **Projectile/trail rendering rework (needs its own review/plan).** Trails
  today are fading per-snapshot dots; the goal is real traces that start at
  the firing position and track the actual trajectory (line/ribbon along the
  path). Natural fit with the prediction-buffer plan's Phase 2/3: fire events
  + re-simulated trajectories yield exact paths instead of sampled positions
  — plan the two together rather than polishing the dot renderer.
- **Skiing/jet "effect color".** New per-player setting (alongside
  `player_color`; must propagate through the roster like the name/color do):
  when skiing is enabled, the capsule's bottom round part glows in the
  effect color; the jet trail uses the effect color too.
- **Map representation review — structures.** The heightmap can't express
  building-like structures, half-pipes, caves/indoors (multi-layer) or
  vertical surfaces (which must be skiable). `map_data.hpp` already models a
  *list* of layers but everything samples layer 0 only. Before adding
  geometry: clarify the representation (normals, collision sampling,
  multi-layer semantics, vertical faces). **Sequencing: after the
  first-person plan, the next plan adds a few very primitive structures to
  experience in 1st person**, driven by this review.

## 3D render path (deferred, non-blocking)

- **Default `render_mode` is still `2d`** — flipping the default to `3d` was
  the last item of the (completed, since removed) 3D-render plan and awaits an
  explicit user go; possibly moot once runtime `2d ↔ side` switching exists.
- **Runtime `2d ↔ 3d` backend switching** — wanted ("should", user
  2026-07-17): toggling the render backend on a live window needs
  SDL_Renderer ↔ SDL_GPU teardown/re-init; its own item, not load-bearing.
- **Chase camera can clip through terrain** — the side/chase camera doesn't
  collide with the heightfield, so a hill between camera and ego cuts the
  view. Deliberately deferred (user, 2026-07-17): the side view is a stepping
  stone to first/third-person, which will need proper camera-terrain handling
  anyway (spring arm / heightfield clamp).
- **Terrain LOD** (clipmaps/CDLOD) — needed when maps outgrow brute-force
  chunk drawing; the chunked terrain mesh (per-chunk bounds) is the hook.
- **Lighting beyond one directional light** (shadows, materials) — if it ever
  exceeds a couple weeks of work, evaluate swapping the backend for Filament
  behind the same render3d interface instead of hand-rolling.
- **Asset meshes / skeletal animation** — capsules suffice until then.

## Config / features not yet enforced

- **`max_players` is not enforced** — the host accepts a single joiner. Enforce
  when multi-joiner `GameHost` lands.
- **Session tuning constants** (`k_simulated_ping_ms`, `k_snapshot_hz`, interp
  delay, correction-smoother knobs) live at the top of `app/session.cpp`; fold
  into `GameConfig` as they become player-facing.

## Hygiene

- **`replay_test` / `state_history_test`** still have local copies of the flat-
  map / agent fixtures; fold into `testing/net_test_util.hpp` when touched.
- **Loadouts / HUD tabs** in the browser panel are placeholders (documented in
  the page) awaiting the loadout data + HUD layout language.

## Playtest-confirm backlog

Changes that landed but the user may not have re-verified since:
- Remote-entity interpolation + own-shot prediction feel.
- Correction smoothing feel on a jittery link.
- Two-machine LAN play generally (the transport only became LAN-capable after
  the INADDR_ANY fix; earlier "two-machine" tests were same-host).
