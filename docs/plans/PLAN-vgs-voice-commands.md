# PLAN-vgs-voice-commands: voice-command menu (VGS) with sampled voice lines

Status: ready
Pair: normal
Backlog source: none. The developer's request in the planning session (2026-10-25), quoted:
> "write a plan to implement a minimum viable product for a vgs-system. it shall consist of the possibility to add a nested list of on-screen command menus (each command is executed with a key). you enter the voice command menu with "v" by default. then you'd have different categories, like "g" for global. [...] This plan adds exactly only these 2 leves (voice commands, and global) and exactly this line (shazbot). However, shall build the platform to add any number of these. In particular, there shall be team-only and global lines, and local lines that are then heard team-only, or globally, or locally. [...] Also play the lines as v->v->s (voice commands -> very fast/vicinity -> shazbot [...]) "locally", I.e., the sound originates from your player model and is heard in the vicinity accordingly (and dopplered etc.)"
> "a) rebind default keys (alt for ego prediction, c for switch camera between 1st and the 3rds, no x, no z (yes, no default to 2d anymore), shift for targeting laser) b) add support for sound files to sound system c) add on-screen menu support (key capture and close if a non-captured key is pressed) d) wire sound to menu."
> "we want soundlines to also be written in the chat (with their lettes in front, e.g., [VGS] Shazbot)"
> "there will be auto-lines from context [...] this is all out of scope, but [...] we need both the onscreen menu way to access the voice lines aswell as a programatic way."

Developer decisions in the session: `bind_fov_hold_out` loses Left Alt and becomes unbound; the tutorial's 2D-to-3D step teaches the toggle-view key and completes on any 3D view; commit the WAV only. Second round, quoted: "add a slider in the settings to scale the voice lines (like hit sounds)" and "Let's have 5 lines per 30s (so they can send some in rapid succession but are then blocked for 30s, or do one every 6s".
Concept sources: `guidance/unbound - gameplay.csv` row ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system"". No `guidance/deviation-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Players press V, G, S and everyone hears "Shazbot!" from a recorded sample, with "[VGS] Shazbot" in chat. V, V, S says it from the speaker's body instead: placed, attenuated and Doppler-shifted, heard only within hearing range.
This is the first sampled sound in the engine and the first quick-communication channel, the core of Tribes public play (gameplay.csv "voicecommands (vgs)").
The menu tree, the line catalogue, the audiences (team, all, nearby) and the placements (radio, positional) are data, so later lines and categories are table rows. One request path serves the menu and any program (later: automatic lines when you laser an enemy).

## Scope

In:
- (a) New input defaults: trajectory preview Left Alt (was C), toggle view C (was Z), side view unbound (was X), FOV hold-out unbound (was Left Alt), marker laser Left Shift (was V), new `bind_voice_menu` V. The tutorial's 2D-to-3D step works with these defaults.
- (b) Sample playback in the audio engine: a WAV decoder, a linear resampler, a voice-line sample bank loaded at start-up, a `k_voice_line` one-shot that plays the sample either centred (radio) or placed at the speaker with Doppler, following the speaker's body while it plays. The shipped asset `sounds/voice/shazbot.wav`.
- (c) The on-screen voice menu: a constexpr menu tree (root V: G "Global" -> S "Shazbot", V "Vicinity" -> S "Shazbot"), key capture while it is open, close on any key that is not in the menu (that key then does its normal job), Escape closes it, captured keys are masked from gameplay until released, drawn as HUD element `voice_menu`.
- (d) Wiring: `VoiceRequest` from the shell to every session thread, wire messages `k_voice_call` / `k_voice_line`, server-side acceptance and recipient rules for team / all / nearby, delivery to the local player, sound plus chat line `[<letters>] <text>` on every receiver.
- (e) Volume: graphics key `voice_line_sound_percent` (0..100, default 100, live, scaled by master), a slider in the in-game settings menu and the browser panel like `hit_sound_percent`.
- (f) Rate limit: a speaker gets at most 5 voice lines into any 30 s window, enforced by the server. A refused line sends the speaker a private "wait" line.

Out (do not add; listed under follow-ups where useful):
- More lines, categories, a team-only menu entry, configurable menu trees, per-player rebinding of menu letters.
- Context or automatic lines (lasering an enemy, roles), bot voice lines.
- A per-player mute; a client-side cooldown display (greying the menu while blocked).
- Voice lines in replays and the live-spool rewind (they are not recorded).
- Local prediction of your own line (it plays when the server's echo arrives, like chat).
- Converting existing synthesized cues to samples.
- Asking `bind_voice_menu` in the tutorial's key walkthrough.

## Current state

- Audio (`src/unbound/audio`, STATUS "Audio"): every cue is synthesized (`sound_cues.hpp` `cueRecipe` -> `synth.hpp` `renderRecipe`). `OneShotVoice` (`voice.hpp`) already plays any mono float PCM at the mixer rate with placement, pitch (Doppler) and reverse. `SoundMixer` (`sound_mixer.hpp`) places positional one-shots at their push position with their push velocity; it caches rendered recipes per `(kind, origin, weapon, intensity)`. The mixer rate is `k_sample_rate = 44100`, private to `sound_player.cpp`. `spatialize` (`spatial.hpp`) tapers to exactly 0 at 150 m (`k_sound_max_mm` in `spatial.cpp`). `voice_budget.hpp`: priority classes, at most 3 one-shots per (source, kind). No file I/O in audio.
- Sound feed (`app/sound_feed.hpp`): `collectSoundScene` builds loop sources per agent. Local play pushes into `sound_queue`, host and joined client into `spool.liveSounds()` (the live-spool gate), in `app/session.cpp`.
- Chat (`world/chat.hpp`, `net/messages.hpp` `k_chat` 26 / `k_chat_line` 27, `server/game_host.hpp` `routeChatOrCommand`/`deliverChat`, `server/game_server.hpp` `chatVisibleTo`): the server decides recipients; the three session mains (`runPhysicsThread`, `runHostThread`, `runClientThread` in `app/session.cpp`) publish `ChatLineTag`s with `publishChatLine` (`app/session_feed.hpp`). `main.cpp` draws chat with ImGui at the rect of the layout's first enabled `chat` element; `render/hud.cpp` skips `k_chat`.
- Wire: `MessageType` ends at `k_damage_taken = 41`. Wire messages have no protocol version; the snapshot version (67) and kernel hash are untouched by this plan.
- Shell (`src/unbound/shell`, MAP "shell"): `routing.hpp` `routeEventStep` classifies events in a fixed stage order (`RouteStage`); `RoutingState` holds the chat field; `requests.hpp` `ShellRequests`/`RequestState`/`issue`; `session_datums.hpp` `ChatRequest`; `controls.hpp` `updateControls` reads `ActionLevels` that `input/input_sampler.hpp` samples from SDL key state; `keys.hpp` `KeyCode` = SDL scancode, `ShellBindings`; `shell.hpp` `FrameLabels` is what the app draws over the frame.
- Bindings: `config/game_config.hpp` (defaults), `config/game_config_fields.cpp` (descriptors), `configs/default.input.cfg` (pinned complete by `config/default_config_files_test`), `app/binding_resolve.cpp` (to `InputBindings`/`ShellBindings`). KEYS.md lists them.
- Tutorial (`app/tutorial_director.cpp`): phase `k_view_3d` reads "Press {side_view}: 3D side view" and completes only when `TutorialAppState::view == TutorialViewKind::k_side_3d` (`app/tutorial_channels.hpp`). The tutorial is local play (free heading), so `ToggleView` from the 2D side view hot-swaps to 3D and enters the last mouselook view (`shell/cameras.cpp` `applyRequestedView`).
- HUD (`render/hud_layout.hpp`): `HudElementType` (no voice menu); `configs/default.hud.cfg` uses `hud_element_1..19`. In the free band bottom-left at logical 1280x720: chat 60..404 x 212..452, status box 16..202 x 592..704, speed bar x 16..44.
- Dependency rules (`scripts/dependency_rules.txt`) already allow every edge this plan needs: `net -> game`, `server -> game`, `audio -> game`, `ui -> game`, `shell -> ui`, `shell -> audio`, `shell -> game`, `app -> *`. No new edge.
- Issues touched (not closed): `low-26-07-09-03-sound-design-upgrades` item (a) "samples" stays open (cues remain synthesized); `low-26-08-03-06-chat-mute-rate-limit` (voice lines are unthrottled too, see follow-ups).

## Design

### Modules and files

| Part | Files (new = N) | Target |
|---|---|---|
| line catalogue (data leaf) | `unbound/game/voice_line.hpp` (N) | `//unbound/game:voice_line` (header only, deps none beyond std) |
| rate rule | `unbound/game/voice_rate.hpp` (N) | `//unbound/game:voice_rate` (header only, deps `:voice_line`) |
| volume key | `config/game_config.hpp`, `config/game_config_fields.cpp`, `configs/default.graphics.cfg`, `app/config_menu.cpp`, `app/main.cpp`, `audio/sound_types.hpp`, `audio/sound_mixer.cpp` | existing |
| menu tree and texts | `src/unbound/ui/voice_menu.{hpp,cpp}` (N) | `//src/unbound/ui:voice_menu` (deps `//unbound/game:voice_line`) |
| sample decode | `src/unbound/audio/sample_bank.{hpp,cpp}` (N) in `:sound`; `sound_types.hpp`, `sound_cues.*`, `sound_mixer.*`, `voice_budget.cpp`, `sound_player.*`, `spatial.cpp` | `//src/unbound/audio:sound`, `:sound_types` (+ dep `//unbound/game:voice_line`) |
| sample loading | `src/unbound/app/voice_samples.{hpp,cpp}` (N) | `//src/unbound/app:voice_samples` |
| asset | `sounds/BUILD.bazel` (N), `sounds/voice/shazbot.wav` (N) | `//sounds:voice_samples` filegroup; data dep of `//src/unbound/app:main`; `dist` `:data_sounds` |
| wire | `src/unbound/net/messages.{hpp,cpp}` | `//src/unbound/net:messages` |
| server | `server/game_server.{hpp,cpp}`, `server/game_host.{hpp,cpp}` | existing |
| feed | `src/unbound/app/voice_feed.{hpp,cpp}` (N), `app/sound_feed.cpp` (`collectSoundScene`), `app/session.{hpp,cpp}`, `app/main.cpp` | `//src/unbound/app:voice_feed` |
| shell | `shell/session_datums.hpp`, `shell/requests.*`, `shell/keys.hpp`, `shell/routing.*`, `shell/controls.*`, `shell/shell.*`, `input/bindings.*` | existing |
| HUD and draw | `render/hud_layout.*`, `render/hud.cpp`, `configs/default.hud.cfg`, `app/shell_panels.*` | existing |
| scene viewer | `tools/scene_viewer/scene_script.*`, `scene_viewer.cpp` | existing |
| rebinds, tutorial | `config/game_config.hpp`, `config/game_config_fields.cpp`, `configs/default.input.cfg`, `app/binding_resolve.cpp`, `app/tutorial_director.cpp` | existing |

Data stays apart from algorithms: `voice_line.hpp` is plain data that net, server, audio, ui and app all name. `PcmClip`/`VoiceSampleBank` and `SourcePose` sit in `audio/sound_types.hpp`; `sample_bank.hpp` holds only the functions.

### Threads and ownership

- Main thread: the shell routes keys, holds the menu state in `RoutingState`, issues `VoiceRequest`, publishes it at frame end to a new `SnapshotBuffer<VoiceRequest>` (latest wins, deduplicated by `request_id`, like `ChatRequest`).
- Session thread (local, host or client) reads the buffer once per iteration:
  - Local play: `GameServer::admitVoiceCall(k_ego_agent_id, call)`; when said, it publishes the chat line and pushes the sound to `sound_queue` directly; when rate-limited, it publishes the wait line.
  - Host: `GameHost::postLocalVoiceCall`, then each iteration drains `takeLocalVoiceLines()` into chat and `spool.liveSounds()`.
  - Joined client: `reliable.send(encodeVoiceCall(call))`. On `k_voice_line` it publishes chat and pushes to `spool.liveSounds()`.
  - The dedicated server routes joiners' calls in `GameHost::handleDatagram`.
- Sound thread: `runSoundThread` takes the `VoiceSampleBank` loaded by `main.cpp` before the thread starts. The mixer resamples each clip once at construction. Nothing is shared mutably.
- The simulation is untouched: no `stepWorld` change, no serialized field, no snapshot bump, no kernel-hash change, no replay format change.

### Decisions (with reasons)

- Audience and placement are two independent axes on every call: `VoiceAudience` {team, all, nearby} decides who receives it (the server's choice); `VoicePlacement` {radio, positional} decides how it sounds. VGS = {shazbot, all, radio}; VVS = {shazbot, nearby, positional}. Team lines exist in the catalogue and on the wire but have no menu entry yet (draft: "exactly only these 2 levels").
- Nearby = the speaker, every spectator (spectators already see every chat), and every body within `k_voice_hearing_radius_mm` = 150 000 mm of the speaker's body, enemies included. The source for 150 m: `spatialize`'s cutoff, so a nearby line reaches exactly those who can hear it. `spatial.cpp` gets `static_assert(k_sound_max_mm == k_voice_hearing_radius_mm)`.
- Spectators cannot speak (dropped by the server); positional placement and the nearby audience need the speaker's body (dropped otherwise). A dead player can still say radio lines to team or all.
- The speaker hears their own line centred (`isPositional` is false for the listener's own source), when the server's echo arrives.
- The chat text is built on each receiver from the ids: `"[" + voiceMenuPath(call) + "] " + text`, e.g. "[VGS] Shazbot", or the text alone for a call no menu leaf says. Scope `k_team` for a team audience, `k_all` otherwise. The letters are the tree's (root letter 'V'), not the receiver's binding.
- Menu letters are scancodes A..Z read through `letterOf` (layout-independent, like every binding). Only non-repeat key downs are classified: a held W's OS repeats never close the menu. Mouse buttons, motion and the wheel never touch it, so you keep firing and looking.
- A captured key (the open key and every letter the menu took) is added to `RoutingState::voice_menu_keys` and masked from gameplay until its key-up. So the S of V-G-S never moves you back, while keys held before opening keep working.
- A non-captured key down closes the menu and goes on to its normal handler (W moves, 1 switches weapon, Y opens chat, M opens the map, V reopens the menu at the root). Escape closes it and does nothing else (no settings menu).
- The menu is open only while `voiceMenuAllowed` holds (in play, no replay or playback, not spectating or in debug spectate, no after-death view, no panel or dialog, chat closed). It closes after a frame's events when that stops holding. In the after-death view V is an ordinary key (it may skip the kill-cam per the kill-cam rules); the next V opens the menu.
- Placement on screen: HUD element `voice_menu`, so it is layout data like chat. A layout without one (every personal HUD file today) draws at the shipped default `k_default_voice_menu_line`, so the menu never silently disappears. `enabled=0` hides it.
- Asset: WAV PCM16 mono 44.1 kHz. The mixer plays mono PCM at its own rate; the resampler keeps a different file rate working. Converted from the developer's mp3 (1.25 s, mono 48 kHz, peak -0.3 dBFS).
- Mix level: `k_voice_line_gain` = 0.5 (engineering choice, -6 dB: the sample peaks near full scale while synth cues sit around 0.25; tuned in playtest).
- Voice class `k_announcer` (the highest), so gunfire never steals a line; the per-source cap of 3 limits one spammer.
- Rate limit is a sliding window: a line is admitted when the speaker said fewer than 5 admitted lines in the last 30 s of server world time (`toNanos(state().tick)`). So five rapid lines are followed by a block until the first of them is 30 s old, and one line every 6 s never blocks. Only admitted lines count; refused and blocked ones do not.
  - The state is server-side metadata per speaker id in `GameServer`, beside the chat ring; it is cleared by `resetWorld` (the world clock restarts there), and a stored time later than now counts as expired.
  - The rule is the same in local play, on a listen host and on a dedicated server.
  - A blocked speaker gets one private server line, "voice lines blocked, wait <n> s" (n = the wait rounded up to whole seconds): through `GameHost::deliverPrivateChat`, or in local play straight to the overlay like a `/`-command reply. Nobody else sees anything.
- Voice volume: `SoundKindVolumes::voice_line`, from `voice_line_sound_percent`, scales `k_voice_line` exactly as `hit_local` scales `k_hit_local` (on top of `k_voice_line_gain` and the master volume).
- Positional lines follow the speaker: `SoundScene` gains each agent's body pose, and the mixer re-places a positional `k_voice_line` at its source's latest pose every chunk (extrapolated like loops), so a skier passing you sweeps in pitch. Other one-shots keep their push position.

### Config, bindings, wire, formats

- Input defaults, in both `game_config.hpp` and `configs/default.input.cfg`:

  | Field | Old | New |
  |---|---|---|
  | `bind_trajectory_preview` | C | Left Alt |
  | `bind_toggle_view` | Z | C |
  | `bind_toggle_slice_view` | X | unbound |
  | `bind_fov_hold_out` | Left Alt | unbound |
  | `bind_marker_laser` | V | Left Shift |
  | `bind_voice_menu` (new, `ConfigSection::k_input`, `BindingField`) | n/a | V |

  `bind_voice_menu` resolves to `ShellBindings::voice_menu` in `app/binding_resolve.cpp`. Update the comments that name the old letters (`game_config.hpp` "C shows the own 2 s trajectory tube, V shines the marker laser."; `ControlsState::trajectory_preview_key`/`marker_laser_key` comments).
  Checked for conflicts:
  - C is also free-fly descend (`shell/keys.hpp` `k_key_c`), but `ToggleView` does nothing in free fly, and a follow camera does not fly.
  - Left Shift is also free-fly boost and the spectator glide modifier; those are spectator contexts, and the laser is play.
  - Holding Left Alt and pressing Enter still cycles the window mode (existing Alt+Enter).
- Volume key `voice_line_sound_percent`:
  - `GameConfig` int, default 100, comment beside `hit_sound_percent`.
  - Descriptor `{"voice_line_sound_percent", ConfigSection::k_graphics, IntField{&GameConfig::voice_line_sound_percent, 0, 100}}` next to the hit-sound keys.
  - The line `voice_line_sound_percent = 100` in `configs/default.graphics.cfg`.
  - Live: add it to `app/config_menu.cpp` `fieldAppliesLive`.
  - `main.cpp`: `kind_volumes_of` fills `voice_line`, and the change detector (`local_kind_percents`, now 4 entries) republishes on an edit.
  - The settings menu and the browser panel render it from the schema with no extra code.
- Tutorial `k_view_3d`: text `{"Press {toggle_view}: 3D view", "Press {toggle_view} to see this world in 3D."}`; it completes when `m_last_app_state.view != TutorialViewKind::k_side_2d`. `k_view_third` and `k_view_first` and every gate stay unchanged.
- Wire: `k_voice_call = 42` (client -> server, reliable), `k_voice_line = 43` (server -> recipient, reliable), inserted before `k_num_messages`. Payload layouts are in the API sketch. Every exhaustive `MessageType` switch gets the two cases (host: `k_voice_call` handled, `k_voice_line` ignored; client: `k_voice_line` handled). No snapshot version bump (no serialized state changes).
- HUD: `configs/default.hud.cfg` `hud_element_20 = type=voice_menu name=voice_menu anchor=bottom-left offset=60,-136 size=240,120` (equal to `k_default_voice_menu_line`). At logical 1280x720 it covers x 60..300, y 464..584: 12 px below chat, 8 px above the status box, right of the speed bar. Bottom-left anchoring only widens those gaps on taller or wider logical viewports, and 1080p is the same logical viewport at 1.5x.
- New data directory `sounds/` (Bazel package): `filegroup(name = "voice_samples", srcs = glob(["voice/*.wav"]), visibility = ["//visibility:public"])`. Found at run time via `platform::resolveRuntimePath("sounds")` (runfiles `_main/sounds/...` like maps). Packaged by `dist` `pkg_files(name = "data_sounds", srcs = ["//sounds:voice_samples"], prefix = "unbound/sounds", strip_prefix = strip_prefix.from_pkg())` in `:data`; `dist/layout_test.py` gains `//sounds:voice_samples` the way it reads `//maps:all_fpsmaps`.
- Asset command (run from the worktree root). The mp3 is untracked in the main checkout at `/ai/unbound/sounds/shazbot.mp3` and absent from a worktree:
  `ffmpeg -i /ai/unbound/sounds/shazbot.mp3 -ac 1 -ar 44100 -c:a pcm_s16le -map_metadata -1 -fflags +bitexact -flags:a +bitexact sounds/voice/shazbot.wav`
  Commit the WAV only.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_voice_hearing_radius_mm` | 150 000 | equals `spatialize`'s cutoff `k_sound_max_mm` (static_assert) | `unbound/game/voice_line.hpp` |
| `k_voice_line_gain` | 0.5 | engineering (-6 dB under a near-full-scale sample; playtest-tuned) | `audio/sound_mixer.hpp` |
| sample format | PCM16 mono 44 100 Hz | the mixer rate `k_sample_rate` in `sound_player.cpp` | asset |
| default menu rect | `offset=60,-136 size=240,120` bottom-left | fits the free band between chat and status box at 1280x720 (see above) | `k_default_voice_menu_line`, `default.hud.cfg` |
| message ids | 42, 43 | next free `MessageType` values | `net/messages.hpp` |
| `k_voice_rate_max_lines` | 5 | developer ("5 lines per 30s") | `unbound/game/voice_line.hpp` |
| `k_voice_rate_window_ns` | 30 000 000 000 | developer ("5 lines per 30s") | `unbound/game/voice_line.hpp` |
| `voice_line_sound_percent` default | 100 | like `hit_sound_percent` | `config/game_config.hpp`, `default.graphics.cfg` |

### Public API sketch

```cpp
// unbound/game/voice_line.hpp  (//unbound/game:voice_line; namespace unbound, inline namespace game)

/// \brief One utterance of the voice-command system: a recorded sample and the text chat shows.
enum class VoiceLineId : std::uint8_t { k_shazbot, k_count };

/// \brief Who a voice line is delivered to. The client's intent only: the server decides the
///   recipients (GameServer::voiceReaches).
enum class VoiceAudience : std::uint8_t {
    k_team,    ///< the speaker's own team and every spectator, like team chat
    k_all,     ///< everyone in the session
    k_nearby,  ///< the speaker, every spectator, every body within k_voice_hearing_radius_mm
    k_count,
};

/// \brief How a voice line sounds.
enum class VoicePlacement : std::uint8_t {
    k_radio,       ///< centred and unattenuated
    k_positional,  ///< from the speaker's body: attenuated, panned, Doppler-shifted, following it
    k_count,
};

/// \brief One voice call: what is said, to whom, from where. The unit every caller (the voice
///   menu, a program) asks for and the server routes.
struct VoiceCall {
    VoiceLineId line = VoiceLineId::k_shazbot;
    VoiceAudience audience = VoiceAudience::k_all;
    VoicePlacement placement = VoicePlacement::k_radio;
    bool operator==(VoiceCall const&) const = default;
};

/// \brief A call the server accepted, as each recipient receives it.
struct VoiceDelivery {
    std::uint64_t speaker = 0;
    VoiceCall call;
    bool operator==(VoiceDelivery const&) const = default;
};

/// \brief A line's chat text and its sample file, relative to the `sounds/` data directory.
struct VoiceLineDescription {
    std::string_view text;
    std::string_view sample_file;
};

/// \brief Every line by VoiceLineId: k_shazbot = {"Shazbot", "voice/shazbot.wav"}.
inline constexpr std::array<VoiceLineDescription,
                            static_cast<std::size_t>(VoiceLineId::k_count)> k_voice_lines{{
    {"Shazbot", "voice/shazbot.wav"},
}};

/// \brief k_voice_lines[line].
/// \pre line < VoiceLineId::k_count.
[[nodiscard]] constexpr VoiceLineDescription const& voiceLineDescription(VoiceLineId line);

/// \brief How far (mm, 3D, inclusive) a k_nearby line carries from the speaker's body; equal to
///   the distance at which spatialize's gain reaches 0 (audio/spatial.cpp static_asserts it).
inline constexpr std::int64_t k_voice_hearing_radius_mm = 150'000;

/// \brief The most voice lines one speaker gets admitted into any k_voice_rate_window_ns.
inline constexpr std::size_t k_voice_rate_max_lines = 5;
/// \brief The sliding window of the voice rate limit, ns of server world time.
inline constexpr std::int64_t k_voice_rate_window_ns = 30'000'000'000;

/// \brief One speaker's admitted voice lines: their server world times (ns), oldest first, at
///   most k_voice_rate_max_lines entries.
struct VoiceRateState {
    std::vector<std::int64_t> said_at_ns;
};
```

```cpp
// unbound/game/voice_rate.hpp  (//unbound/game:voice_rate; namespace unbound, inline namespace game)

/// \brief How long (ns) the speaker of `state` must wait at `now_ns` before a line is admitted;
///   0 when one is admitted now.
/// \detail An entry t is in the window when t <= now_ns and now_ns - t < k_voice_rate_window_ns
///   (an entry later than now_ns is expired: the world clock restarted). Fewer than
///   k_voice_rate_max_lines entries in the window: 0. Otherwise the oldest of the in-window
///   entries t0 gives t0 + k_voice_rate_window_ns - now_ns (> 0). Pure.
[[nodiscard]] std::int64_t voiceRateWaitNs(VoiceRateState const& state, std::int64_t now_ns);

/// \brief Records a line admitted at `now_ns`: drops every entry outside the window (as in
///   voiceRateWaitNs), appends now_ns, then keeps only the newest k_voice_rate_max_lines.
/// \pre voiceRateWaitNs(state, now_ns) == 0 (the caller admits only then).
void recordVoiceLine(VoiceRateState& state, std::int64_t now_ns);
```

```cpp
// src/unbound/ui/voice_menu.hpp  (//src/unbound/ui:voice_menu; namespace unbound::ui)

/// \brief An index into k_voice_menu.
using VoiceMenuNodeId = std::uint8_t;
/// \brief The node the voice-menu key opens.
inline constexpr VoiceMenuNodeId k_voice_menu_root = 0;

/// \brief One node of the voice-menu tree.
/// \detail `letter` ('A'..'Z') is the key that selects the node from its parent; the root's is
///   'V'. A leaf has `call` set and child_count 0; every other node has no call and at least one
///   child. A node's children are the consecutive nodes [first_child, first_child + child_count).
struct VoiceMenuNode {
    char letter = 'V';
    std::string_view label;
    std::optional<VoiceCall> call;
    VoiceMenuNodeId first_child = 0;
    std::uint8_t child_count = 0;
};

/// \brief The tree: root 'V' "Voice" -> 'G' "Global" -> 'S' "Shazbot" {k_shazbot, k_all,
///   k_radio}; root -> 'V' "Vicinity" -> 'S' "Shazbot" {k_shazbot, k_nearby, k_positional}.
/// \detail Invariants (a new row must keep them): node 0 is the root; every other node is the
///   child of exactly one node; child ranges lie inside the array; sibling letters are distinct
///   and in 'A'..'Z'; no two leaves say the same VoiceCall.
inline constexpr std::array<VoiceMenuNode, 5> k_voice_menu{{
    {'V', "Voice", std::nullopt, 1, 2},
    {'G', "Global", std::nullopt, 3, 1},
    {'V', "Vicinity", std::nullopt, 4, 1},
    {'S', "Shazbot", VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_all,
                               VoicePlacement::k_radio}, 0, 0},
    {'S', "Shazbot", VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                               VoicePlacement::k_positional}, 0, 0},
}};

/// \brief What a letter does at an open node: descend to `node`.
struct VoiceMenuDescend { VoiceMenuNodeId node = 0; };
/// \brief What a letter does at an open node: say `call` (the menu closes).
struct VoiceMenuSay { VoiceCall call; };
/// \brief What a letter does at an open node: nothing in the menu (the menu closes, the key goes on).
struct VoiceMenuMiss {};
using VoiceMenuStep = std::variant<VoiceMenuMiss, VoiceMenuDescend, VoiceMenuSay>;

/// \brief The step `letter` takes from the open node `at`.
/// \pre at < k_voice_menu.size() and k_voice_menu[at] is not a leaf.
/// \detail The child of `at` whose letter equals `letter` exactly (uppercase): a non-leaf child
///   gives VoiceMenuDescend{child}, a leaf VoiceMenuSay{its call}. No such child (another
///   letter, a lowercase letter, any other char) gives VoiceMenuMiss. Pure.
[[nodiscard]] VoiceMenuStep stepVoiceMenu(VoiceMenuNodeId at, char letter);

/// \brief The node the letters `path` reach from the root, the root letter first: "V" is the
///   root, "VG" the Global node. nullopt when `path` is empty, does not start with the root's
///   letter, misses a child on the way, or ends on a leaf. Pure.
[[nodiscard]] std::optional<VoiceMenuNodeId> voiceMenuNodeAt(std::string_view path);

/// \brief The letters from the root to the leaf that says `call`, the root letter first:
///   "VGS" for {k_shazbot, k_all, k_radio}, "VVS" for {k_shazbot, k_nearby, k_positional};
///   nullopt when no leaf says `call`. Pure.
[[nodiscard]] std::optional<std::string> voiceMenuPath(VoiceCall call);

/// \brief The chat text of a delivered `call`: "[" + voiceMenuPath(call) + "] " +
///   voiceLineDescription(call.line).text, e.g. "[VGS] Shazbot"; the text alone when
///   voiceMenuPath is nullopt. Pure.
[[nodiscard]] std::string voiceChatText(VoiceCall call);

/// \brief One drawn row of the open menu.
struct VoiceMenuRow {
    char letter = 'A';
    std::string label;
};
/// \brief What the open menu shows.
struct VoiceMenuView {
    std::string title;
    std::vector<VoiceMenuRow> rows;
};

/// \brief The view of the open node `at`: title = the letters from the root to `at`, a space,
///   then its label ("V Voice", "VG Global"); rows = its children in tree order, each with its
///   letter and label.
/// \pre As stepVoiceMenu.
[[nodiscard]] VoiceMenuView voiceMenuView(VoiceMenuNodeId at);
```

```cpp
// src/unbound/audio/sound_types.hpp  (additions)

enum class SoundKind : std::uint8_t {
    /* ... existing kinds unchanged ... */
    k_voice_line,  ///< a voice line's recorded sample (SoundEvent::voice_line, voice_placement)
};

/// \detail (SoundEvent, appended to the existing \detail) `voice_line` and `voice_placement`
///   are read by k_voice_line only: which sample plays and whether it is placed. For a
///   k_voice_line, `source_id` is the speaker (nullopt when the producer does not know the
///   speaker's body) and `source_position`/`source_velocity` the speaker's body at push time.
struct SoundEvent {
    /* ... existing fields unchanged ... */
    VoiceLineId voice_line = VoiceLineId::k_shazbot;
    VoicePlacement voice_placement = VoicePlacement::k_radio;
};

/// \brief One agent's body pose of a producer iteration: world mm, mm/s.
struct SourcePose {
    std::uint64_t source_id = 0;
    SoundVec3 position;
    SoundVec3 velocity;
};

/// \detail (SoundScene, new member) `agents`: every agent's body pose of the iteration (the source
///   a positional k_voice_line follows), in world order.
struct SoundScene {
    TapeState tape;
    std::int64_t stamp_ns = 0;
    std::vector<LoopSource> loops;
    std::vector<SourcePose> agents;
};

/// \brief Mono PCM in [-1, 1] at `sample_rate` Hz.
struct PcmClip {
    int sample_rate = 0;
    std::vector<float> samples;
};

/// (SoundKindVolumes, new member and \detail) `float voice_line = 1.0F;` scales k_voice_line.

/// \brief Every voice line's decoded sample, indexed by VoiceLineId; an empty entry has none.
using VoiceSampleBank =
    std::array<std::optional<PcmClip>, static_cast<std::size_t>(VoiceLineId::k_count)>;
```

```cpp
// src/unbound/audio/sample_bank.hpp  (in //src/unbound/audio:sound)

/// \brief Decodes a RIFF/WAVE file of 16-bit integer PCM, one channel.
/// \detail Reads the 12-byte header ("RIFF", a 4-byte size, "WAVE"), then chunks in order (a
///   4-byte id, a 4-byte little-endian payload size, the payload, one pad byte after an odd
///   size), skipping every chunk except "fmt " and "data". The "fmt " chunk must precede "data"
///   and declare format tag 1 (PCM), 1 channel, a sample rate > 0 and 16 bits per sample. The
///   samples are the data chunk's little-endian int16 values divided by 32768. nullopt for: a
///   missing or wrong header; no "fmt " or no "data" chunk; "data" before "fmt "; another format
///   tag, channel count or bit depth; sample rate 0; a chunk whose declared size runs past the
///   end of `bytes`; an odd data size. An empty data chunk gives a clip with no samples. Pure.
[[nodiscard]] std::optional<PcmClip> decodeWav(std::span<std::byte const> bytes);

/// \brief `samples` at `from_rate` Hz resampled to `to_rate` Hz by linear interpolation.
/// \pre from_rate > 0; to_rate > 0.
/// \detail from_rate == to_rate returns `samples` unchanged. Otherwise the result has
///   round(n * to_rate / from_rate) samples, at least 1 when n > 0; out[i] interpolates linearly
///   at source position i * from_rate / to_rate, clamped to the last sample. Empty in, empty out.
///   A constant signal stays constant; out[0] == samples[0]. Pure.
[[nodiscard]] std::vector<float> resampleLinear(std::span<float const> samples, int from_rate,
                                                int to_rate);
```

```cpp
// src/unbound/audio/sound_cues.hpp  (changed contracts)

/// (cueRecipe, cueDurationNs) \pre event.kind != SoundKind::k_voice_line (a sample has no recipe).

/// (isPositional, appended) k_voice_line: true exactly when voice_placement is k_positional,
///   source_id is set and source_id != listener_agent.

/// (voiceClass, appended) k_voice_line -> k_announcer.
```

```cpp
// src/unbound/audio/sound_mixer.hpp  (changed)

/// \brief The mix gain every voice-line sample is scaled by (engineering; playtest-tuned).
inline constexpr float k_voice_line_gain = 0.5F;

/// \pre sample_rate > 0.
/// \detail Each present clip of `samples` is resampleLinear'd from its rate to `sample_rate` and
///   scaled by k_voice_line_gain once, here.
explicit SoundMixer(int sample_rate, VoiceSampleBank const& samples = {});

/// (setScene, appended) Keeps scene.agents as the poses positional voice lines follow (until
///   the next setScene).
/// (push, appended) A k_voice_line plays the prepared clip of event.voice_line (never a recipe,
///   never the cue cache), backwards when event.reversed; it is dropped when the bank had no clip
///   for that line. Admission, epoch and positional rules are those of every one-shot.
/// (renderChunk, appended) A positional k_voice_line whose source_id names a pose of the last
///   adopted scene is placed at extrapolatePosition(pose.position, pose.velocity, tape rate,
///   cursor - scene stamp) and pitched by dopplerFactor with pose.velocity, and that becomes its
///   last pose; without such a pose it keeps its last pose (initially its push position and
///   velocity). Every other one-shot is placed as before.
```

```cpp
// src/unbound/audio/sound_player.hpp  (changed)
/// (runSoundThread) new trailing parameter `VoiceSampleBank const* samples`, handed to the
///   SoundMixer constructor. \pre every pointer is non-null and outlives the call.
void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume,
                    SnapshotBuffer<SoundKindVolumes>* kind_volumes,
                    VoiceSampleBank const* samples);
```

```cpp
// src/unbound/app/voice_samples.hpp  (//src/unbound/app:voice_samples)

/// \brief Every voice line's sample: `sounds_dir` / voiceLineDescription(line).sample_file read
///   whole and decodeWav'd. A missing or undecodable file leaves that entry empty and prints one
///   line "[sound] voice line '<sample_file>': missing" or "...: undecodable".
[[nodiscard]] VoiceSampleBank loadVoiceSamples(std::filesystem::path const& sounds_dir);
```

```cpp
// src/unbound/app/sound_feed.hpp  (collectSoundScene, appended to its \detail)
///   Then per agent, in world order: SourcePose{agent_id, body.position, body.velocity} in
///   `agents`.
```

```cpp
// src/unbound/app/voice_feed.hpp  (//src/unbound/app:voice_feed)

/// \brief The chat line a delivered voice line shows: from_agent = delivery.speaker, scope
///   k_team when the audience is k_team else k_all, text ui::voiceChatText(delivery.call). Pure.
[[nodiscard]] ChatLine voiceChatLine(VoiceDelivery const& delivery);

/// \brief The one-shot a delivered voice line plays.
/// \detail kind k_voice_line, origin k_local, weapon k_none, voice_line = call.line,
///   voice_placement = call.placement, intensity 1, play_at now_ns, tape epoch epoch_ns,
///   reversed false. When `agents` holds an agent with spawn.agent_id == delivery.speaker:
///   source_id = speaker, source_position and source_velocity its body's (toSoundVec3,
///   toSoundVelocity); otherwise no source_id and zero vectors (so it plays centred). Pure.
[[nodiscard]] SoundEvent voiceLineSound(VoiceDelivery const& delivery,
                                        std::vector<PlayerState> const& agents,
                                        std::int64_t now_ns, std::int64_t epoch_ns);
```

```cpp
// src/unbound/net/messages.hpp  (additions)

k_voice_call = 42,  ///< client -> server: one VoiceCall (reliable)
k_voice_line = 43,  ///< server -> one recipient: one VoiceDelivery (reliable)

/// \brief A voice call (unbound/game/voice_line.hpp), client -> server through
///   net/reliable_stream. Payload after the type byte: line, audience, placement, one byte each.
std::vector<std::byte> encodeVoiceCall(VoiceCall const& call);
/// \brief A delivered voice line, server -> one recipient through net/reliable_stream. Payload
///   after the type byte: speaker (8 bytes, little-endian), then line, audience, placement, one
///   byte each.
std::vector<std::byte> encodeVoiceLine(VoiceDelivery const& delivery);
/// \brief The VoiceCall encodeVoiceCall wrote.
/// \detail Throws std::runtime_error on a datagram of another type, a payload shorter than 3
///   bytes, or a line, audience or placement byte >= its enum's k_count. Bytes after the payload
///   are ignored. Round trip: decodeVoiceCall(encodeVoiceCall(c)) == c for every valid c.
VoiceCall decodeVoiceCall(std::vector<std::byte> const& datagram);
/// \brief The VoiceDelivery encodeVoiceLine wrote; the same rules with a payload of at least
///   8 + 3 bytes. Round trip identity for every valid delivery.
VoiceDelivery decodeVoiceLine(std::vector<std::byte> const& datagram);
```

```cpp
// src/unbound/server/game_server.hpp  (additions)

/// \brief Whether `speaker` may say `call` now.
/// \detail false while teamOf(speaker) is k_spectator_team; false for a k_positional placement
///   or a k_nearby audience while `speaker` has no body in the world; true otherwise (a
///   bodiless player may say a radio line to k_team or k_all).
[[nodiscard]] bool acceptsVoiceCall(std::uint64_t speaker, VoiceCall call) const;

/// \brief What admitVoiceCall decided.
enum class VoiceAdmissionKind : std::uint8_t { k_said, k_refused, k_rate_limited };
/// \brief admitVoiceCall's verdict; `wait_ns` > 0 only for k_rate_limited
///   (voiceRateWaitNs's value).
struct VoiceAdmission {
    VoiceAdmissionKind kind = VoiceAdmissionKind::k_said;
    std::int64_t wait_ns = 0;
};

/// \brief Admits `call` from `speaker` at the server's world time toNanos(state().tick).
/// \detail k_refused when !acceptsVoiceCall(speaker, call) (nothing recorded); else
///   k_rate_limited with wait_ns = voiceRateWaitNs(speaker's state, now) when that is > 0
///   (nothing recorded); else k_said, and recordVoiceLine(speaker's state, now). Each speaker id
///   has its own VoiceRateState, empty at first; resetWorld empties every one.
[[nodiscard]] VoiceAdmission admitVoiceCall(std::uint64_t speaker, VoiceCall call);

/// \brief Whether `delivery` reaches `viewer`.
/// \detail k_all: every viewer. k_team: exactly chatVisibleTo(ChatLine{delivery.speaker,
///   ChatScope::k_team, {}}, viewer) (the speaker's own team, every spectator). k_nearby:
///   `viewer` is the speaker; or viewer is on k_spectator_team; or both have a body and the
///   Euclidean 3D distance between their body positions is <= k_voice_hearing_radius_mm. A
///   speaker without a body reaches only itself and spectators.
[[nodiscard]] bool voiceReaches(VoiceDelivery const& delivery, std::uint64_t viewer) const;
```

```cpp
// src/unbound/server/game_host.hpp  (additions)

/// \brief Routes `call` from `speaker`: the one entry for the host's own menu, a joiner's
///   k_voice_call and any program (later bots and context lines).
/// \detail GameServer::admitVoiceCall(speaker, call) decides. k_refused: nothing happens.
///   k_rate_limited: only deliverPrivateChat(speaker, {"voice lines blocked, wait <n> s"}) with
///   n = ceil(wait_ns / 1e9). k_said: VoiceDelivery{speaker, call} goes, exactly once each, to every recipient
///   GameServer::voiceReaches admits: k_ego_agent_id's local queue (takeLocalVoiceLines) on a
///   listen host only (configureServerInfo's local_player_is_playing), and every joiner with an
///   agent id as one k_voice_line on its reliable stream. Never fed to the record feed, never
///   kept for a later joiner's Hello. handleDatagram routes a joiner's k_voice_call with its
///   agent id (a joiner without one is ignored) and ignores an inbound k_voice_line.
/// \pre Called on the thread that ticks and polls this host.
void routeVoiceCall(std::uint64_t speaker, VoiceCall call);
/// \brief The host's own voice call: routeVoiceCall(k_ego_agent_id, call).
void postLocalVoiceCall(VoiceCall call);
/// \brief Voice lines delivered to the local player since the last call, in delivery order;
///   drained, so each is returned once.
[[nodiscard]] std::vector<VoiceDelivery> takeLocalVoiceLines();
```

```cpp
// src/unbound/shell/session_datums.hpp  (addition)

/// \brief Sent from the main thread to the session thread when the player says a voice line:
///   from the voice menu or from any program in the shell (issue it into ShellRequests::voice).
/// \detail Same request_id dedup pattern as ChatRequest (0 = never requested). Intent only: the
///   server accepts the call and decides the recipients; the line is heard and shown only when
///   it comes back (local play: at once, if accepted).
struct VoiceRequest {
    std::uint64_t request_id = 0;
    VoiceCall call;
};

// src/unbound/shell/requests.hpp  (additions)
//   ShellRequests::voice (std::optional<VoiceRequest>), RequestState::next_voice = 1, and
/// \brief Issues a voice request on `ids.next_voice` into `out.voice` (see the RespawnRequest
///   overload).
void issue(RequestState& ids, ShellRequests& out, VoiceRequest request);

// src/unbound/app/session.hpp: runPhysicsThread, runHostThread and runClientThread each gain a
//   trailing `SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr` (null: no voice
//   requests). A new request_id is handled once:
//   - local play: GameServer::admitVoiceCall(k_ego_agent_id, call); k_said delivers it to the
//     ego, k_rate_limited publishes the same "voice lines blocked, wait <n> s" line as a
//     k_server_chat_agent_id chat line, k_refused does nothing;
//   - host: GameHost::postLocalVoiceCall;
//   - client: reliable k_voice_call.
//   Every VoiceDelivery the thread receives (local: its own accepted one; host:
//   takeLocalVoiceLines; client: each decoded k_voice_line) publishes voiceChatLine through
//   publishChatLine and pushes voiceLineSound over the thread's current world agents (local:
//   to sound_queue; host and client: to spool.liveSounds()).
```

```cpp
// src/unbound/shell/keys.hpp  (additions)

/// \brief The letter of a letter key: 'A' + (key - k_key_a) for SDL_SCANCODE_A..SDL_SCANCODE_Z
///   (4..29); nullopt for every other key. Pure.
[[nodiscard]] constexpr std::optional<char> letterOf(KeyCode key);
//   ShellBindings::voice_menu (ResolvedKey, from bind_voice_menu).

// src/unbound/input/bindings.hpp  (addition)

/// \brief Sets false the level of every action one of whose two key slots equals a key of
///   `keys`. Mouse and wheel bindings are not read; an unbound slot (0) and a key 0 in `keys`
///   match nothing; an empty `keys` changes nothing. Pure.
/// \pre levels is non-null.
void dropKeyLevels(InputBindings const& bindings, std::span<std::uint32_t const> keys,
                   ActionLevels* levels);
```

```cpp
// src/unbound/shell/routing.hpp  (additions)

/// \brief The voice menu said `call`: the shell issues VoiceRequest{0, call}.
struct SayVoiceLine { VoiceCall call; };
//   ShellCommand gains SayVoiceLine.

//   RoutingState gains:
//   /// The open voice menu's node; nullopt while closed.
//   std::optional<ui::VoiceMenuNodeId> voice_menu;
//   /// The keys the voice menu took (its open key and every letter it captured), each removed
//   /// on its key up; updateControls masks their actions (dropKeyLevels) meanwhile.
//   std::vector<KeyCode> voice_menu_keys;

//   RouteStage gains k_voice_menu (right after k_start, before k_chat_open) and
//   k_voice_menu_open (right after k_killcam_repeat, before k_spawn_release).

/// \brief Whether the voice menu may be open: app_mode k_playing; not in a replay
///   (in.session->replay_mode) and no playback (replay_playback_active, live_playback); not
///   spectating and not in debug spectate; no after-death view (killcam_on, death_zoom_active);
///   no panel open (key walkthrough, settings, loadout screen) and no tutorial dialog; the chat
///   field closed (state.chat_input_open). Pure.
[[nodiscard]] bool voiceMenuAllowed(RoutingState const& state, FrameInputs const& in,
                                    RouteContext const& context);

/// (routeEventStep \detail, two handlers added at the stages above)
///   - k_voice_menu: a key up whose key is in voice_menu_keys removes it and goes on. While the
///     menu is open: a repeat key down whose key is in voice_menu_keys ends the event (no
///     command), any other repeat goes on; a non-repeat Escape down closes the menu and ends the
///     event; a non-repeat key down whose letterOf gives a letter that stepVoiceMenu turns into
///     VoiceMenuDescend moves the menu there, adds the key to voice_menu_keys and ends, and into
///     VoiceMenuSay gives SayVoiceLine{call}, closes the menu, adds the key and ends; any other
///     non-repeat key down (no letter, or VoiceMenuMiss) closes the menu and goes on. Button,
///     motion, wheel and text events go on and leave the menu as it is. Captured events have
///     consumer k_shell.
///   - k_voice_menu_open: a non-repeat voice-menu key down (ShellBindings::voice_menu) while
///     the menu is closed and voiceMenuAllowed holds opens it at k_voice_menu_root, adds the
///     key to voice_menu_keys and ends the event.
```

```cpp
// src/unbound/shell/shell.hpp  (additions)

//   FrameLabels gains:
//   /// The open voice menu, ui::voiceMenuView of RoutingState::voice_menu; nullopt while closed.
//   std::optional<ui::VoiceMenuView> voice_menu;
/// (stepShell \detail, appended) SayVoiceLine issues VoiceRequest{0, call} into requests.voice
///   (as a step's frame actions). Step 3, after the events: an open voice menu closes when
///   voiceMenuAllowed fails on the live state (voice_menu_keys kept). updateControls reads
///   RoutingState::voice_menu_keys as ControlsContext::masked_keys. The labels carry the menu
///   as the frame ends it.

// src/unbound/shell/controls.hpp
//   ControlsContext gains `std::vector<KeyCode> masked_keys;   ///< keys the voice menu holds`
/// (updateControls \detail, after the input_live drop) dropKeyLevels(*in.input_bindings,
///   masked_keys, &levels) before every later use of the levels (FOV, preview and laser keys,
///   key mapper).
```

```cpp
// src/unbound/render/hud_layout.hpp  (additions)

//   HudElementType gains k_voice_menu (grammar word `voice_menu`; the same keys as `chat`:
//   name, anchor, pivot, offset, size, enabled). Drawn by the app, never by render:hud (like
//   k_chat). No HUD gate.

/// \brief The shipped voice-menu element line, the same as configs/default.hud.cfg's.
inline constexpr std::string_view k_default_voice_menu_line =
    "type=voice_menu name=voice_menu anchor=bottom-left offset=60,-136 size=240,120";

/// \brief The element the voice menu draws in: `layout`'s first k_voice_menu element, enabled or
///   not; else the parse of k_default_voice_menu_line. Pure.
[[nodiscard]] HudElement voiceMenuElement(HudLayout const& layout);

// src/unbound/app/shell_panels.hpp  (addition)

/// \brief Draws the open voice menu as one ImGui window over `rect` (logical UI px): the HUD
///   panel background (k_hud_panel_bg_alpha), the title row, then one row "[<letter>] <label>"
///   per entry; rows below rect's bottom are not drawn. Takes no input. Called by main.cpp after
///   the chat overlay when FrameLabels::voice_menu is set and voiceMenuElement(active layout) is
///   enabled, with resolveHudRect of that element; by the scene viewer the same way.
void drawVoiceMenu(ui::VoiceMenuView const& view, render::HudRect rect);

// tools/scene_viewer/scene_script.hpp  (addition)
/// `--voice-menu PATH`: draws the voice menu open at ui::voiceMenuNodeAt(PATH) ("V" root, "VG"
///   Global) over the frame, in the `--hud` layout's voice_menu element (the default element
///   without `--hud`). A PATH voiceMenuNodeAt refuses is the parse error
///   "invalid --voice-menu '<PATH>'" (exit 2).
std::optional<ui::VoiceMenuNodeId> voice_menu;
```

## Acceptance criteria

1. With `GameConfig{}` and with `configs/default.input.cfg`: trajectory preview Left Alt, toggle view C, side view unbound, FOV hold-out unbound, marker laser Left Shift, voice menu V. `default_config_files_test` passes with `bind_voice_menu` in the file.
2. In the tutorial with default keys, phase `k_view_3d` reads "Press {toggle_view}" with the bound key substituted, and completes on any non-2D view; X unbound never blocks the course.
3. `decodeWav` accepts the shipped `sounds/voice/shazbot.wav` (mono, 44.1 kHz) and rejects every malformed class in its `\detail`.
4. `loadVoiceSamples(resolveRuntimePath("sounds"))` from `bazel run //src/unbound/app:main` finds the sample (no "[sound] voice line" message); the dist `:data` zip contains `unbound/sounds/voice/shazbot.wav`.
5. A `k_voice_line` with `k_radio` plays centred for every listener; with `k_positional` it is placed, attenuated by distance and Doppler-shifted, and while it plays its placement follows the speaker's pose from each new scene. Your own positional line is centred.
6. V opens the menu at the root in play; V G S issues exactly one `VoiceRequest{shazbot, all, radio}`; V V S exactly one `{shazbot, nearby, positional}`; the menu is closed afterwards.
7. While the menu is open: a non-menu key closes it and still does its job in the same frame; Escape closes it and opens no settings; OS repeats of a held key do not close it; mouse buttons and wheel do not affect it; captured keys' actions stay off until released; keys held before opening keep their actions.
8. The menu cannot open (and closes) while spectating, in debug spectate, in a replay or playback, in the after-death view, with chat, settings, the loadout screen, the key walkthrough or a tutorial dialog open, or off the play screen.
9. The menu draws at the layout's `voice_menu` element, or at `k_default_voice_menu_line` when the layout has none; at logical 1280x720 (720p, and 1080p at 1.5x) its default rect overlaps no other element of `configs/default.hud.cfg`, and the existing overlap-free promise for that file still holds at every logical viewport it covers.
10. Every receiver shows a chat line `[VGS] Shazbot` (or `[VVS] ...`) from the speaker, scope team for a team audience, and plays the line; with k_nearby only bodies within `k_voice_hearing_radius_mm` (plus speaker and spectators) receive it, on a listen host, a dedicated server and local play alike.
11. Spectators' calls, and positional or nearby calls from a bodiless speaker, are dropped by the server (nothing sent, nothing shown).
12. `voice_line_sound_percent` appears in the in-game settings menu and the browser panel, defaults to 100, and an edit changes the loudness of the next voice line without a restart; 0 silences voice lines only.
13. Every speaker gets at most `k_voice_rate_max_lines` admitted lines in any `k_voice_rate_window_ns`; a blocked line is heard and shown by nobody, and only the speaker gets the private wait line. This holds in local play, on a listen host and on a dedicated server.
14. No snapshot-version, kernel-hash or replay-format change; `stepWorld` untouched; `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` and `tools/run_tests.sh` pass.

## Test contract

Do not test: the value of `k_voice_line_gain`, the value of `k_voice_hearing_radius_mm` (test against the constant, not 150 m), the menu rect's pixels, the WAV asset's length or content, labels or node count beyond the two documented paths, log strings, exception messages. The two paths "VGS"/"VVS", their calls and the chat text format `"[<path>] <text>"` are the documented contract and may be pinned.

- `voiceLineDescription`: every id below `k_count` has a non-empty text and a sample file ending in ".wav". Precondition violation (`k_count`): undefined; do not test.
- `k_voice_menu` (structural, holds for any future rows): root at 0 with letter 'V' and no call; leaves have a call and no children, non-leaves no call and at least one child; ranges in bounds; every non-root node has exactly one parent; sibling letters distinct and in 'A'..'Z'; no duplicate leaf calls.
- `stepVoiceMenu`: for root and each non-leaf, each child letter gives Descend (non-leaf child) or Say (leaf child) with the right node or call; a letter not among the children, a lowercase child letter and '\0' give Miss. Documented paths: root 'G' then 'S' says {shazbot, all, radio}; root 'V' then 'S' says {shazbot, nearby, positional}. A leaf or out-of-range `at`: precondition, do not test.
- `voiceMenuNodeAt`: "V" gives root; "VG" gives the node from which 'S' says the VGS call; "", "G", "VX", "VGS" (a leaf), lowercase "vg": nullopt.
- `voiceMenuPath`: both documented calls give "VGS"/"VVS"; a call no leaf says (e.g. {shazbot, team, radio}) gives nullopt; for every leaf, `voiceMenuNodeAt(path minus its last letter)` plus `stepVoiceMenu(last letter)` says that leaf's call (round trip).
- `voiceChatText`: documented calls give "[VGS] " / "[VVS] " followed by the line's description text; a call without a path gives the text alone.
- `voiceMenuView`: rows equal the children in order (letter and label); the title starts with the node's path letters; the row count equals child_count.
- `decodeWav` (build byte buffers in the test): valid mono PCM16 at two different rates gives that rate and samples s/32768 (check -32768 to -1.0 and 16384 to 0.5); an unknown chunk before "fmt " and one between "fmt " and "data" (odd size with pad byte) are skipped; an empty data chunk gives zero samples. nullopt for each class: too short or wrong "RIFF"/"WAVE"; no fmt; no data; data before fmt; format tag 3; 2 channels; 8 or 24 bits; rate 0; a chunk size past the end; an odd data size.
- `resampleLinear`: equal rates is identity; 44100 to 48000 and 48000 to 44100 give the documented length; a constant input stays constant; out[0] equals in[0]; a ramp stays monotone; empty gives empty.
- `SoundKindVolumes::voice_line`: a mixer with `voice_line` 0 renders a voice line silent while other kinds still sound; 0.5 gives half the amplitude of 1 (relation, not an absolute level). The default config field round-trips 0..100, and out of range warns and defaults like the other `IntField`s.
- `isPositional` / `voiceClass` for `k_voice_line`: positional only for k_positional with a source that is not the listener; radio never; no source never; class `k_announcer`.
- `SoundMixer` (pure, render chunks): a mixer built with a bank holding a clip plays a radio `k_voice_line` centred (left equals right, non-zero); a missing line in the bank produces no voice (`oneShotVoices` empty after push); a positional line from a source whose scene pose moves from the listener's left to its right changes its stereo balance across chunks; with the source moving toward the listener its pitch rises (compare against a stationary source's playback length or zero-crossing count, not an exact factor); a line from a source absent from later scenes keeps playing at its last pose; the bank clip at a rate different from the mixer's plays for the duration of the clip resampled to the mixer rate (within one chunk).
- `collectSoundScene`: `agents` holds one pose per world agent in world order with that agent's position and velocity; existing loop sources unchanged.
- `loadVoiceSamples` (temp dir): a valid WAV under the line's file name fills the entry; a missing file and a garbage file leave it empty.
- `voiceChatLine` / `voiceLineSound`: scope team only for a team audience; text equals `ui::voiceChatText`; the speaker present in `agents` gives source_id and its body position and velocity; an absent speaker gives no source_id; kind, line, placement, play_at and epoch as documented.
- `encodeVoiceCall`/`decodeVoiceCall`, `encodeVoiceLine`/`decodeVoiceLine`: round trip for every audience x placement and a large speaker id; wrong type tag, truncated payload (each length below the minimum) and each enum byte equal to its `k_count` throw; trailing bytes are ignored.
- `GameServer::acceptsVoiceCall`: spectator speaker false for every call; bodiless speaker true for radio team/all, false for positional or nearby; a speaker with a body true for every call.
- `voiceRateWaitNs` / `recordVoiceLine` (state against the constants, never 5 or 30 s as literals):
  - `k_voice_rate_max_lines` lines recorded at one instant: the next wait equals the window, and at window minus 1 ns the wait is 1 ns.
  - At exactly the window after the first line the wait is 0.
  - Lines spaced window / max_lines apart are always admitted for many windows.
  - An empty state waits 0.
  - Entries later than now count as expired.
  - Recording never leaves more than max_lines entries.
- `GameServer::admitVoiceCall`:
  - A refused call does not count against the limit.
  - After max_lines said calls in one instant, the next is k_rate_limited with wait_ns > 0; stepping the server forward by the wait gives k_said again.
  - Two speakers do not share a limit.
  - `resetWorld` clears the limit.
- `GameServer::voiceReaches`: k_all every viewer (teammate, enemy, spectator, bodiless). k_team: teammate and spectator yes, enemy no (equals `chatVisibleTo` for the same pair). k_nearby: viewer at distance exactly the radius yes, the radius plus 1 mm no, a vertical-only separation counts in 3D, speaker itself yes, spectator yes anywhere, bodiless viewer no, a bodiless speaker reaches only itself and spectators.
- `GameHost::routeVoiceCall` (with `LoopbackLink` joiners, as `net_session_test` does): an accepted k_all call sends one `k_voice_line` to every joiner with an id and queues one for the ego on a listen host only; a k_nearby call reaches the near joiner and not the far one; a dropped call sends nothing; a rate-limited call sends one private chat line to the speaker only and no `k_voice_line` to anyone; `takeLocalVoiceLines` drains; the record feed holds no `k_voice_line`; a joiner's `k_voice_call` routes with its own agent id; a joiner without an id is ignored.
- `issue(VoiceRequest)`: stamps `next_voice`, advances it, latest wins in a frame; other counters untouched.
- `letterOf`: k_key_a gives 'A', SDL_SCANCODE_Z (29) gives 'Z', 3 and 30 and k_key_space give nullopt.
- `dropKeyLevels`: an action bound to a dropped key in either slot goes false; one held through the other slot is still dropped when either slot matches (documented "one of whose two key slots"); unrelated actions keep their levels; mouse-only bindings untouched; empty keys and key 0 change nothing.
- `voiceMenuAllowed`: true in plain play; false for each listed gate on its own.
- `routeEventStep` voice handlers (unit, through the routing API): open with V; descend with G; S gives one `SayVoiceLine` and closes; W non-repeat down closes and reaches its later handler (route continues, e.g. a later view key bound to it fires); Escape closes and gives no `OpenSettings`; a repeat of a held unrelated key keeps the menu open; a button down keeps it open; captured keys enter `voice_menu_keys` and leave on key up; V with the menu closed but `voiceMenuAllowed` false does not open it.
- `updateControls`: with `masked_keys` holding the move-back key, `move_back` is off although sampled on; after release (empty) it follows the sample.
- `voiceMenuElement`: a layout with a `voice_menu` element returns it (also when `enabled=0`); a layout without one returns the parse of `k_default_voice_menu_line`; `configs/default.hud.cfg`'s element equals that default.
- Tutorial director: `k_view_3d` completes for `k_side_3d`, `k_third` and `k_first`, not for `k_side_2d`.
- Scene script: `--voice-menu V` and `--voice-menu VG` parse to the matching nodes; `--voice-menu VGS`, `--voice-menu X`, `--voice-menu ""` are parse errors.

Smoke scenario (the app's entry points): in a `shell_smoke_test`-style test, feed `stepShell` three frames with key events V, G, S (each down then up, default bindings) in play. Frame 3's `ShellRequests::voice` is set with `{k_shazbot, k_all, k_radio}`, no other frame has one, `FrameLabels::voice_menu` is set in frames 1 and 2 and unset in 3, and `ControlsOutput::levels[k_move_back]` is false in frame 3 although the sampled levels hold S.
Then hand `VoiceDelivery{speaker, that call}` to `voiceChatLine`/`voiceLineSound` and push the sound into a `SoundMixer` built with a one-clip bank: the chat text is "[VGS] Shazbot" and the mixer renders non-silent centred audio.

## Playtest steps

The orchestrator files these under a new area (suggest `VGS`). Use a fresh player set, or `./play --config default`; personal input files keep the old keys.

1. Menu and global line: `./play --config default` (local play, 3D). Press V: a small panel appears bottom-left between chat and the status box, title "V Voice", rows "[G] Global" and "[V] Vicinity". G: "VG Global", "[S] Shazbot". S: "Shazbot!" plays centred once, the panel closes, chat shows "<your name>: [VGS] Shazbot". Wrong: the panel overlaps chat or the status box; the sample clips, distorts, or plays twice. Over-corrected: noticeably louder than your disc explosion, or so quiet you strain to hear it.
2. Capture and close rules: hold W, press V G S: you keep running forward, S never makes you back up. Open V, press W, 1 or Y: the menu closes and W moves, 1 switches weapon, Y opens chat. Open V, press Escape: menu closes, no settings menu. Open V and fire or turn the mouse: the menu stays. Wrong: a menu letter leaks into movement, or Escape opens settings.
3. Vicinity, Doppler and follow: `./play --host --config default` and `./play --connect 127.0.0.1 --config default` (two windows; the default server config is `tdm` with 5 bots; pick opposite teams with F1/F2). At about 20 m with the speaker to your left, the speaker does V V S: heard from the left, quieter than at 3 m, chat "[VVS] Shazbot" on both. At over 150 m: not heard and no chat line on the far client. The speaker skis past you at over 50 m/s while saying VVS: the voice moves with the body and drops in pitch as it passes, with no click. Wrong: the voice stays where it started, or is heard map-wide.
4. Global reach and spectators: on the same pair, VGS from either side is heard centred by both and by a third client spectating (F8). A spectator cannot open the menu.
5. Rebinds: C cycles first / third person, hold Left Alt shows the own path tube, hold Left Shift the marker laser, X and Z do nothing, Middle Mouse still zooms in. `./play --tutorial`: after the 2D boss, "Press C" leaves 2D into 3D and the third / first person steps follow.
6. Volume and rate limit: in the settings menu (Escape), set "voice_line_sound_percent" to 30 and say VGS. It is clearly quieter at once, and the hit sounds are unchanged. At 0 it is silent. Back at 100, press V G S six times quickly: five lines play; the sixth plays nothing and you see "voice lines blocked, wait <n> s" with n near 30. On the two-window pair the other client shows five lines and no wait message. One line every 7 s is never blocked.
7. Placement at 720p: steps 1-6 run at the default config's 1920x1080. Set graphics `window_width = 1280`, `window_height = 720` (a named copy of the default set) and repeat step 1. Expect the same layout at 1x, no overlap, readable text.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. The plan can run in parallel with plans that touch neither audio, net messages, shell routing, `session.cpp` nor `dist/`. FIX2 (audio events) touches the same audio files: never run both at once.

1. Rebinds and tutorial (part a): `game_config.hpp` defaults and comments, `bind_voice_menu` descriptor plus `default.input.cfg` line, `ShellBindings::voice_menu` plus `binding_resolve.cpp`, tutorial `k_view_3d` text and completion; fix tests that assumed the old letters (use the binding, not the letter).
2. Data leaves: `//unbound/game:voice_line` (with the rate constants and `VoiceRateState`); `//unbound/game:voice_rate`; `//src/unbound/ui:voice_menu`; `letterOf` in `shell/keys.hpp`; `dropKeyLevels` in `input/bindings.*`. Tests for each. No users yet.
3. Samples in audio (part b): `sound_types.hpp` additions (`k_voice_line`, event fields, `SourcePose`, `SoundScene::agents`, `PcmClip`, `VoiceSampleBank`) with the `:sound_types` dep on `//unbound/game:voice_line`. Then `sample_bank.*`, the `sound_cues` contracts (every `SoundKind` switch gets `k_voice_line`), the mixer constructor, push, follow and gain, the `spatial.cpp` static_assert, `SoundKindVolumes::voice_line` with the `voice_line_sound_percent` key (descriptor, default file, live list, `main.cpp` publish), the `runSoundThread` parameter, `collectSoundScene` poses, `app:voice_samples`. Then `main.cpp` loads the bank and passes it, the `sounds/` package plus the converted WAV, the `app:main` data dep, `dist` `:data_sounds` plus `layout_test`.
4. Wire and server (part d, server side): `MessageType` 42/43 with encode/decode, every exhaustive `MessageType` switch gets the two cases (the client session's `k_voice_line` case may `break` until step 5), `GameServer::acceptsVoiceCall`/`admitVoiceCall` (rate state cleared in `resetWorld`)/`voiceReaches`, `GameHost::routeVoiceCall`/`postLocalVoiceCall`/`takeLocalVoiceLines` plus the `handleDatagram` case.
5. Session wiring (part d, client side): `VoiceRequest`, `ShellRequests::voice`, `RequestState::next_voice`, `issue`; `app:voice_feed`; the three session mains' trailing `voice_buffer` and their delivery handling; `main.cpp` creates the buffer, publishes `requests.voice`, passes it. Nothing issues requests yet.
6. HUD element and draw (part c, view): `HudElementType::k_voice_menu` with its grammar, `k_default_voice_menu_line`, `voiceMenuElement`, the `render/hud.cpp` skip, `hud_element_20` in `default.hud.cfg`; `FrameLabels::voice_menu` (unset); `drawVoiceMenu` plus the `main.cpp` call; scene viewer `--voice-menu`. Art check (after `bazel build //tools/scene_viewer`): `bazel-bin/tools/scene_viewer/scene_viewer --out generated/sv/vgs/vg_1280x720 --map flat --hud configs/default.hud.cfg --match --voice-menu VG --size 1280x720`, and the same with `--out generated/sv/vgs/vg_1920x1080 --size 1920x1080`. Add them as `tools/scene_viewer/scenes/vgs_menu.sh` in the canned-scene form.
7. Menu input (part c, control): `RoutingState` fields, `SayVoiceLine`, `voiceMenuAllowed`, the two `RouteStage`s and handlers, `stepShell` (issue, step-3 close, labels), `ControlsContext::masked_keys` plus `updateControls`; the smoke scenario.

## Open questions

None.

## Out of scope / follow-ups

- Team-only menu entries and more lines and categories (Tribes 2's full VGS tree): rows in `k_voice_lines` and `k_voice_menu` plus a WAV each.
- Programmatic automatic lines (laser on an enemy, role-aware): call `issue(..., VoiceRequest{...})` from the shell, or `GameHost::routeVoiceCall` on the server.
- Per-player mute of voice lines: extend `low-26-08-03-06-chat-mute-rate-limit`. Its chat rate limit could reuse the pure sliding-window shape of `voice_rate.hpp`.
- Client-side cooldown display: grey the menu and show the remaining wait while blocked.
- Voice lines in replays and the live-spool buffer (record feed plus replay thread).
- Instant local playback of your own line (predicted, deduplicated against the echo).
- `bind_voice_menu` in the tutorial key walkthrough and in KEYS.md's tutorial section (KEYS.md itself is the orchestrator's update).
- `low-26-07-09-03-sound-design-upgrades` (a): synthesized cues could now move to samples through the same bank.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (every edge is already in `scripts/dependency_rules.txt`).
- [x] Simulation invariants in GUIDELINES.md hold (no `stepWorld`, state, wire-snapshot or time change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
