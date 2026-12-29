/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/config/config_section.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_limit.hpp"

namespace unbound {

/// \brief The frame cap's bounds: the `max_render_fps` descriptor's range and frameDeadlineNs's
///   clamp.
inline constexpr double k_min_render_fps = 30.0;
inline constexpr double k_max_render_fps = 1000.0;

/// \brief The `ui_scale_percent` descriptor's range (render::uiViewport's `scale_percent`).
inline constexpr int k_min_ui_scale_percent = 50;
inline constexpr int k_max_ui_scale_percent = 200;

// User configuration, read at launch. This module is deliberately SDL-free
// and sim-free: key bindings are stored as SDL scancode NAMES (strings like
// "A", "Left Ctrl") and resolved to real scancodes at the app edge (main.cpp),
// so the config core stays testable headlessly and the same data can later
// round-trip through the browser config UI unchanged.
//
// player_name / player_color / effect_color are join-time METADATA (never
// 100 Hz sim state): announced at join and broadcast via the host's roster,
// so every screen shows the same names/colors. A config-menu edit re-announces
// it live, mid-session (main.cpp's identity_buffer -> shell/session_datums.hpp's
// IdentityRequest) -- no restart or reconnect needed. Custom loadouts will
// join this struct the same way.
struct GameConfig {
    // -- Video --
    int window_width = 1280;
    int window_height = 720;
    double max_render_fps = 240.0;
    // On: the display's refresh paces the frames and max_render_fps is not used. Off:
    // max_render_fps caps the frame rate (presents without waiting for the display). Applies live.
    bool vsync = true;
    // Percent of the automatic UI scale; restart-to-apply. It cannot raise the scale above the one
    // that keeps a 1280x720 logical viewport, so at 1280x720 values above 100 change nothing. Not
    // an advanced field. A value outside [k_min_ui_scale_percent, k_max_ui_scale_percent] or not an
    // integer keeps the default (100) and warns.
    int ui_scale_percent = 100;
    // Master audio gain as a PERCENT, 0 (silent) to 100 (full), scaling the
    // sound thread's final mixed output -- an integer so the menu's drag widget
    // steps in whole percent instead of snapping across a [0,1] float range.
    // Grouped with graphics for now (one settings tab). Applies live: a
    // config-menu edit republishes to the sound thread with no restart. May
    // move to a dedicated audio section if audio/visual settings are split
    // later.
    int master_volume_percent = 100;
    // Per-cue volumes as a PERCENT, 0 (silent) to 100 (full), applied live and
    // scaled by master_volume_percent: hit_sound_percent is the instant local
    // hit tick, hit_confirm_sound_percent the server's confirmation (ka-tching
    // for a midair included), getting_hit_sound_percent the hurt cue,
    // voice_line_sound_percent every voice-command line.
    int hit_sound_percent = 100;
    int hit_confirm_sound_percent = 100;
    int getting_hit_sound_percent = 100;
    int voice_line_sound_percent = 100;
    // The voice pack directory under sounds/voice/ each faction's voice lines play from; lines a
    // pack lacks play from that faction's stand-in pack (standin_deep, standin_core,
    // standin_merc). Restart to apply.
    std::string voice_pack_deep = "standin_deep";
    std::string voice_pack_core = "standin_core";
    std::string voice_pack_merc = "standin_merc";
    // The female voice banks' pack directories, chosen like the male ones above; lines a pack
    // lacks play from standin_<faction>_female. Restart to apply.
    std::string voice_pack_deep_female = "standin_deep_female";
    std::string voice_pack_core_female = "standin_core_female";
    std::string voice_pack_merc_female = "standin_merc_female";
    // Render backend: "2d" (the SDL_Renderer slice view) or "3d" (the SDL_GPU
    // path). Default "2d" pending an explicit switch-over.
    // Any other value warns and keeps the default.
    std::string render_mode = "2d";
    // View mode at launch: "side" (the classic slice chase view), "third"
    // (third-person mouselook, free heading) or "first" (first-person eye view,
    // free heading). Any other value warns and keeps the default. CLIENT
    // presentation, toggled live via bind_toggle_view / bind_toggle_slice_view
    // below. "third"/"first" require render_mode = 3d (otherwise the
    // view stays side with a printed reason); in a joined session they apply
    // once the server announces a free heading, and a clamped session stays in
    // the side view.
    std::string view_mode = "side";
    // How suits are drawn: "body" (the primitive body: head, torso, backpack, two-segment arms
    // and legs), "capsule" (the low-fidelity option: the collision capsule) or "mesh" (the
    // generated meshes per body part). 3D only: the 2D view always draws capsules. The tokens are
    // render/suit_model.hpp's suitModelFromToken words. Any other value is rejected at parse
    // time (the EnumField path). Applies live: a config-menu edit changes the next frame.
    // Defaults to "mesh".
    std::string suit_model = "mesh";
    // How finely the generated suit meshes are built (3D only): "high" (the default) or "ultra"
    // (about twice the triangles on curved surfaces). The tokens are render/mesh_quality.hpp's
    // meshQualityFromToken words. Any other value is rejected at parse time (the EnumField path).
    // Read once when the renderer is created: an edit takes effect at the next launch.
    std::string mesh_quality = "high";
    // Whether suit bodies move (3D only): true (the head follows the look, the
    // body leans in flight and crouches on skis) or false (the rigid body, only the arms move; for
    // weaker PCs). Applies live: a config-menu edit changes the next frame.
    bool body_motion = true;
    // Whether a suit that leaves the world falls into loose body parts (3D
    // only): true (the parts fall, rest and fade within five seconds) or false (the body just
    // vanishes; for weaker PCs). Applies live: a config-menu edit changes the next frame.
    bool death_debris = true;
    // Glow strength of the 3D view in percent, 0 to 200; graphics section; applies live.
    // Out-of-range or non-integer values keep the default and warn. 0 is fully off: the bloom
    // passes are skipped and no draw adds its emissive term, so every effect draws exactly as
    // it does without glow.
    int glow_percent = 100;
    // The most local lights (explosions, rounds and thruster flames lighting terrain and
    // structures) the 3D view draws per frame, 0 to 128; graphics section; applies live.
    // Out-of-range or non-integer values keep the default and warn. 0 is fully off: terrain and
    // structures draw exactly as they do without local lights.
    int local_lights = 32;
    // How far from the player the out-of-bounds grid shows, in metres, 0 to 200; graphics
    // section; applies live. Out-of-range or non-integer values keep the default and warn. The
    // grid is fully drawn within half this distance and fades out toward it; 0 never draws it
    // in game (the map-select border still shows).
    int bounds_grid_distance_m = 50;
    // How much of the board (feet) roll of a ski lock the ego's own first-person view rolls by,
    // in percent, 0 to 100 (default 33); graphics
    // section; applies live. Out-of-range or non-integer values keep the default and warn. 0 is
    // no tilt; the flight lean never rolls the view. With body_motion false there is no board
    // roll, so the view never rolls whatever this value.
    int first_person_tilt_percent = 33;
    // How much of the ego's own suit its first-person view draws (3D only): "no" (nothing,
    // not even held weapons or the robot arms), "med" (held and stowed weapons and items,
    // utility and carrier arm, forearms and hands; the default) or "high" (as med with the
    // whole suit as seen from third person except the head; ski board,
    // thrusters and contact shadow too). Any other value is rejected at parse time (the
    // EnumField path). Applies live: a config-menu edit changes the next frame. The tokens are
    // render/self_view.hpp's selfViewFromToken words.
    std::string self_view = "med";
    // The three third-person view ports: whether bind_toggle_view's cycle
    // visits each, and where its camera sits -- distance back along the heading, height above
    // the framed suit's head top (negative = below it) and side offset (+ right of the body, -
    // left). Port 1 is centred overhead; ports 2 and 3 sit over the left and right shoulder.
    // Applies live (read each frame).
    bool third_1_enabled = true;
    double third_1_distance_m = 3.0;
    double third_1_height_m = 0.6;
    double third_1_side_m = 0.0;
    bool third_2_enabled = true;
    double third_2_distance_m = 2.5;
    double third_2_height_m = -0.2;
    double third_2_side_m = -1.0;
    bool third_3_enabled = true;
    double third_3_distance_m = 2.5;
    double third_3_height_m = -0.2;
    double third_3_side_m = 1.0;
    // The window's display mode (config/window_mode.hpp's WindowMode, by token): "borderless"
    // (desktop-size, no title bar -- fills the screen with an instant alt-tab), "fullscreen"
    // (exclusive fullscreen at the display's own desktop resolution) or "windowed" (a plain,
    // non-resizable window_width x window_height window, centred). Defaults to "borderless" so a
    // first launch fills the screen instead of dropping a small window with a captured mouse onto
    // a large desktop. Unlike the rest of `graphics`, this one DOES apply live and is written back
    // to the active graphics config the moment it changes: F11 / Alt+Enter cycle it in place
    // (app/main.cpp), and editing this field in the settings menu applies immediately too.
    std::string window_mode = "borderless";

    // -- Field of view (3D view only; horizontal degrees at the window's real aspect) --
    // fov_deg is the rest value; hold-zoom keys pull the view to fov_min_deg / fov_max_deg,
    // step keys and the first-person mouse wheel move it by fov_step_deg, and every change
    // glides over fov_transition_ms (0 = instant). Read off `config` each frame: all five
    // apply live. Ordering is enforced where they are read (render/fov.hpp normalizeFovRange):
    // the smallest of the three is the zoomed-in end, the largest the wide end.
    int fov_min_deg = 45;
    int fov_deg = 90;
    int fov_max_deg = 110;
    int fov_step_deg = 5;
    int fov_transition_ms = 100;

    // -- Spectator cameras (spectators, replays and the F5 fly; live) --
    // Free fly: base speed in m/s (5..60, the range the wheel scales it within, ui::FreeFly) and
    // the Shift multiplier.
    // Fly-to glide: top speed, acceleration and turn rate.
    double spectator_fly_speed_mps = 15.0;
    double spectator_fly_boost = 4.0;
    double spectator_flyto_max_speed_mps = 139.0;
    double spectator_flyto_accel_mps2 = 60.0;
    double spectator_flyto_turn_dps = 120.0;

    // -- Player identity --
    std::string player_name = "player";
    // 0-255 each ("player_color = #RRGGBB" in the file). Defaults to the
    // prototype's ego green.
    int player_color_r = 76;
    int player_color_g = 204;
    int player_color_b = 127;
    // Join metadata like player_color ("effect_color = #RRGGBB"), propagated
    // through the roster: the color of the skiing capsule-bottom glow and the
    // jet trail. Defaults to a readable cyan.
    int effect_color_r = 51;
    int effect_color_g = 204;
    int effect_color_b = 255;
    // Game domain. Join metadata like player_color ("player_gender = male|female"), announced
    // through the roster: the body and voice other players see and hear for this player (no
    // gameplay effect). Any other value is rejected at parse time (the EnumField path). Applies
    // live.
    std::string player_gender = "male";
    // A stable per-player id, announced alongside name/color as join metadata
    // (unbound/state/agent_identity.hpp AgentIdentity::uid) so the server's stats accumulator
    // survives a reconnect (a fresh connection otherwise gets a fresh agent
    // id and loses its row -- see server/game_server.hpp PlayerStats). Stored
    // as 16 lowercase hex digits (a random 64-bit value) rather than a
    // GameConfig int field: the descriptor table has no 64-bit int kind, and
    // this is an opaque token, never arithmetic. Empty = "no stable identity
    // yet" -- loadGameConfigFromDomains generates and persists one on first
    // run, so an absent value never blocks a join; the server treats it as
    // advisory only (see game_server.hpp setAgentUid), never authenticated,
    // so a forged value can adopt another player's PAST stats row but cannot
    // touch a currently-connected player's live one. A central identity
    // service is the mid-term fix; this is the interim.
    std::string player_uid;
    // The local colour scheme: "default" (each player's own colours), "canonical" (the team's
    // colours, MERC's in a teamless mode) or "override" (canonical plus the per-side mixins below).
    // Any other value is rejected at parse time (the EnumField path). Applies live.
    std::string color_scheme = "default";
    // The override mixins ("color_<side>_<role> = #RRGGBB" and "color_<side>_<role>_percent",
    // 0-100) for the own and the enemy side, per role (team, player, effect, projectile). Read
    // only under color_scheme = override; 0 % changes nothing. Apply live.
    int color_own_team_r = 255;
    int color_own_team_g = 255;
    int color_own_team_b = 255;
    int color_own_team_percent = 0;
    int color_own_player_r = 255;
    int color_own_player_g = 255;
    int color_own_player_b = 255;
    int color_own_player_percent = 0;
    int color_own_effect_r = 255;
    int color_own_effect_g = 255;
    int color_own_effect_b = 255;
    int color_own_effect_percent = 0;
    // The own projectile colour defaults to CORE's player colour (canonicalTeamColors(1).player).
    int color_own_projectile_r = 85;
    int color_own_projectile_g = 205;
    int color_own_projectile_b = 235;
    int color_own_projectile_percent = 0;
    int color_enemy_team_r = 255;
    int color_enemy_team_g = 255;
    int color_enemy_team_b = 255;
    int color_enemy_team_percent = 0;
    int color_enemy_player_r = 255;
    int color_enemy_player_g = 255;
    int color_enemy_player_b = 255;
    int color_enemy_player_percent = 0;
    int color_enemy_effect_r = 255;
    int color_enemy_effect_g = 255;
    int color_enemy_effect_b = 255;
    int color_enemy_effect_percent = 0;
    // The enemy projectile colour defaults to DEEP's player colour (canonicalTeamColors(2).player).
    int color_enemy_projectile_r = 240;
    int color_enemy_projectile_g = 120;
    int color_enemy_projectile_b = 60;
    int color_enemy_projectile_percent = 0;
    // Whether this player has finished the 2D tutorial course at least
    // once: false = not yet (main.cpp routes a fresh local session there instead of free play,
    // and the browser panel's Play buttons grey out), true = done. Written by main.cpp the first
    // frame the tutorial reports completed; otherwise never touched by the game itself.
    bool tutorial_completed = false;
    // The unit the speed bar's number and caption are drawn in: "kmh" | "ms" | "mph"
    // (render/speed_unit.hpp's speedUnitFromToken words). Any other value is rejected at parse
    // time (the EnumField path). Applies live: a config-menu edit changes the HUD's speed
    // readout the next frame, no restart.
    std::string speed_unit = "kmh";
    // Whether a joined client (--connect) records its own replay from the
    // moment the server announces its map, and local play from its start (off by default), at
    // which fidelity ("low" | "high"; any other value is rejected at parse time), and whether this
    // player's local, hosting or joined session keeps the in-memory "last 60 s" high-fidelity ring
    // that bind_replay_save_ring saves (off by default). Read once at session start; files go to
    // replays/ in the run tree.
    bool client_record_replays = false;
    std::string client_replay_fidelity = "low";
    bool replay_ring = false;
    // The spectator rewind buffer: whether this player's hosting or
    // joined session keeps the whole current map in memory as a low-fidelity replay, so a watching
    // spectator can pause, rewind and catch up (on by default; about 2 MB per minute). Read once
    // at session start; never written to disk.
    bool spectator_rewind_buffer = true;
    // The kill-cam: when another player kills you in a hosted or joined session
    // with the rewind buffer on, replay the last 2 s before your death from the killer's eyes
    // while your held re-spawn waits (on by default). Read once at session start.
    bool kill_cam = true;
    // Whether a spawn screen opened by M with a complete funnel and a remembered spot closes
    // on a loadout or spawn pick (on by default); off, the player leaves it with M or Escape.
    bool auto_close_spawn_screen = true;
    // Local play's simulated round-trip in ms (session/local_session.hpp runPhysicsThread): above
    // 0 the ego is predicted and reconciled over an in-process link of this latency, 0 renders the
    // server directly. Read once at session start.
    int simulated_ping_ms = 60;

    // -- World / net --
    // A catalogue stem or a map file path ending in .map.ubd; read through mapFilePath.
    std::string map_path = "dangerous_crossing_ta";
    // The port a hosted server listens on; the schema accepts 1-65535.
    int net_port = 7777;
    // Whether a hosting session (--host / --serve / the dedicated server) tries a
    // UPnP IGD port forward for net_port on start: true = try, releasing the mapping on a
    // clean stop; false = never touch the router.
    bool upnp = true;

    // -- Serving (listen-server AND the dedicated `--serve` runnable) --
    // Shown in the server browser / Play tab via the k_server_info query.
    std::string server_name = "unbound server";
    // Player places, the listen host's own included; bots do not count. Range
    // 1..k_max_players_limit; the default seats a 16v16. Carried in server info so browsers can
    // display it.
    int max_players = 32;
    /// \brief Spectator places beside the player places (config key `max_spectators`, advanced,
    ///   0..k_max_players_limit).
    /// \detail A joiner that has not picked a side counts as a spectator. When it does not fit
    ///   beside max_players, the loaders warn (connectionLimitWarning), this value stays as
    ///   configured, and the session offers spectatorPlaces(max_players, max_spectators).
    int max_spectators = k_default_max_spectators;
    // Whether a served session clamps every client to a shared plane. "none"
    // (default) = unclamped: each client's view decides its heading (third/
    // first get free mouselook heading). "y0" = clamped to the fixed y=0
    // slice, reproducing shared-slice networked play. "no_slice" =
    // unclamped like "none", and clients may not use the 2D slice view
    // (mouselook only). The listen-host and the dedicated --serve both honor
    // this and announce it to joiners.
    std::string server_clamp = "none";
    // The password `/admin <password>` in chat checks on a hosted server. Empty (the default):
    // the hosting session generates a random one at start and prints it. `off`: admin login is
    // off.
    std::string admin_password;
    // Seconds a spectator who is not an admin, not the listen host's ego and not a queue entrant
    // watches the match late (GameHost::spectatorDelayed). A joiner that has not picked a team
    // yet is late too, and so is a player on a team that has been without a body for 60 s in
    // total while owed one (GameHost::joinerDelayed). Whoever watches late cannot use commands
    // (`/admin` excepted) or vote. The server browser's overview is as late (OverviewLog).
    // 0 = no delay. Range 0-300. Captured once at host start like respawn_delay_s.
    int spectator_delay_s = 0;
    // Seconds a fresh spawn spends held (materialising) before it can move,
    // fire or take damage: confirming a pick publishes the RespawnRequest
    // immediately, stamped with this delay as AgentVitals::
    // spawn_hold_remaining_ns (physics/physics_world.hpp), and the on-screen
    // countdown reads that authoritative hold back down to 0. A rule of the
    // match, not a client preference -- announced to joiners (net/
    // messages.hpp SessionInfoData) so the whole session shares one value.
    // 0 = spawn live immediately. A re-spawn after a death stays held past this
    // until the player presses SPAWN NOW.
    double respawn_delay_s = 3.0;
    // How far apart (metres, plan-view) a same-team spawn reservation must
    // stay from another: a pick within this of a teammate's own chosen point
    // is refused and relocated (rules/spawn_select.hpp's reservationBlocks).
    // A rule of the match, announced to joiners like respawn_delay_s so a
    // joiner's picker refuses against the SAME value the server enforces.
    double spawn_reservation_distance_m = 5.0;
    // Match mode the server starts with (game/game_mode.hpp's ModeKind, by modeName) + ModeRules
    // overrides, applied on top of rulesFor(game_mode) at server start. The default is ctf on
    // dangerous_crossing_ta; /force mode changes the mode in game (and a vote will, once votes
    // exist).
    std::string game_mode = "ctf";
    int team_count = 0;
    int score_limit = 0;
    // Round-based modes: matches (duel sets) per map, ModeRules::match_limit. 0 keeps the preset,
    // -1 turns the limit off, N > 0 overrides. Range -1..100.
    int match_limit = 0;
    // Round-based modes: seconds a map runs before the map verdict decides it,
    // ModeRules::map_time_limit_s. 0 keeps the preset, -1 turns the map clock off, N > 0
    // overrides. Range -1..86400.
    int map_time_limit_s = 0;
    int time_limit_s = 0;
    int warmup_s = 0;
    int intermission_s = 0;
    // Whether same-team damage is applied: true turns it on, false leaves the mode's preset
    // alone. Consulted by the damage path; the config only carries and announces it.
    bool friendly_fire = false;
    // ModeRules::suit_cap_thirds per suit: the share of a team, in thirds (0..3), that may field
    // the suit. -1 keeps the mode's preset; unlike the other mode keys, 0 is meaningful here (the
    // suit is closed). Range -1..3.
    int suit_cap_light = -1;
    int suit_cap_medium = -1;
    int suit_cap_heavy = -1;
    // Seconds an unheld flag (flying or dropped) waits before it returns home on its own
    // ModeRules::flag_return_s, SessionRules::flag_return_ns. Defaults to the one
    // value every mode preset shares (60s; no mode overrides it); 0 in a
    // config file means "keep the preset", the same zero-means-preset idiom as the other fields
    // above, which here happens to be the same number.
    int flag_return_s = 60;
    // ISSUE 26-09-28-23 CTF overtime: browser server-tab row and scene-viewer overtime unchecked
    // Minutes of CTF overtime (ModeRules::overtime_min for k_ctf only; every other mode keeps 0):
    // -1 unlimited sudden death, 0 none (the match always ends at the time limit), N > 0 minutes.
    // Always applied for ctf (no "0 keeps the preset": 0 is meaningful). Range -1..600.
    int ctf_overtime_min = 5;
    // ModeRules::flag_kill_holder: what a kill by a flag carrier is worth (points in ffa, lives
    // taken in tdm). Always applied; 0 is meaningful. Range 0..1000.
    int flag_kill_holder = 1;
    // ModeRules::flag_kill_others: what a kill by anyone else is worth; 0 means only the flag
    // carrier scores. Always applied. Range 0..1000.
    int flag_kill_others = 1;
    // ModeRules::flag_hold_score: points per second for carrying a flag, ffa only; 0 = none.
    // Always applied. Range 0..1000.
    int flag_hold_score = 0;
    // Test-bot count for local play/serving. The default is 0; 0 means no bots at all.
    // Suits cycle light/medium/heavy past 3. Range 0..k_max_bots; a value outside the range
    // keeps the default with one note.
    int bots = 0;
    // Team id the bots spawn on, IF that team exists in the running mode
    // ([1, ModeRules::team_count]); otherwise they are teamless (team 0).
    int bot_team = 0;
    // Whether a hosting session
    // (--host, --serve, the dedicated server) records a replay of every map from the start (true,
    // the default), and at which fidelity ("low" | "high"; any other value is rejected at parse
    // time). `/record` and bind_replay_record start and stop recording at any time either way.
    bool record_replays = true;
    std::string replay_fidelity = "low";

    // -- Input --
    // Mouse look sensitivity, expressed the way players compare it across
    // games: how far the hand travels for one full turn. mouse_dpi is the
    // device's counts per inch; mouse_cm_per_360 the centimetres of physical
    // movement for a 360 deg turn (LOWER = more sensitive). With
    // mouse_fov_scaling on this holds at the rest FOV fov_deg; a zoomed FOV
    // scales it (see below). The app derives
    // radians-per-pixel from the pair (shell/mouse_sensitivity.hpp) and reads it
    // per frame, so both apply live.
    int mouse_dpi = 800;
    double mouse_cm_per_360 = 30.0;
    // Input domain. Scale mouse look by fovSensitivityScale(the FOV target the controls set
    // last frame, the rest FOV fov_deg as normalizeFovRange orders it)
    // (shell/mouse_sensitivity.hpp): zoomed in turns slower, zoomed out faster. Every look site
    // of a frame uses the same scale. Applies live.
    bool mouse_fov_scaling = true;
    // Up to two names per action ("bind_x = Name, Name" in the file; names may
    // contain spaces, hence the comma separator). A name is either an SDL
    // scancode name, one of the mouse BUTTONS "Mouse Left" / "Mouse Middle" /
    // "Mouse Right" / "Mouse X1" / "Mouse X2" (movement actions only -- weapon
    // slots are keyboard-only), or one of the mouse WHEEL directions
    // "Mouse Wheel Up" / "Mouse Wheel Down" (accepted for every action, a
    // one-frame level per notch -- see input/bindings.hpp's
    // WheelNotches). An empty name = unbound slot. Fire (left mouse) and aim
    // stay hardwired to the mouse for now.
    struct Binding {
        std::string primary;
        std::string secondary;
    };
    Binding bind_move_left{"A", "Left"};
    Binding bind_move_right{"D", "Right"};
    // Free-heading second movement axis (unclamped sim mode; ignored by the 2D
    // slice sim). Defaults W/S.
    Binding bind_move_forward{"W", ""};
    Binding bind_move_back{"S", ""};
    // Elemental bindings: each names one action the key mapper composes into
    // commands (input/keymap.hpp). The shipped layout binds the elemental down
    // (Left Ctrl, jet down) and ski (Space, ski and, with attach_mode = hold,
    // attach) apart, so a skier who jets is not pulled down.
    Binding bind_up{"", ""};
    Binding bind_down{"Left Ctrl", ""};
    Binding bind_jump{"", ""};
    Binding bind_ski{"Space", ""};
    Binding bind_attach{"", ""};
    // Mouse Right only: W belongs to bind_move_forward (a W default here would
    // make holding forward also flip the jet modifier in free-heading mode).
    Binding bind_jet{"Mouse Right", ""};
    // Composite bindings: each expands to more than one elemental action in
    // the key mapper (bind_ski_down = ski + down, bind_up_jump = jump + up,
    // bind_up_jet = jet + up, never a jump, bind_up_jump_jet = jump on the ground/attached, jet +
    // up airborne). Only bind_up_jump (Left Shift) is bound by default.
    Binding bind_ski_down{"", ""};
    Binding bind_up_jump{"Left Shift", ""};
    Binding bind_up_jet{"", ""};
    Binding bind_up_jump_jet{"", ""};
    Binding bind_fire{"Mouse Left", ""};
    // The arm's throw: spins up on press, launches a
    // grenade on release once fully charged. Independent of bind_fire -- the
    // hand weapon keeps firing while the arm charges/throws.
    Binding bind_throw{"F", ""};
    // The melee attack: a direct-use, "always ready" swing, independent of
    // current_slot -- fire (left mouse) with the melee slot equipped swings too.
    // E, or the second thumb button.
    Binding bind_melee{"E", "Mouse X2"};
    // Manual magazine reload: only meaningful for the equipped slot while it holds a
    // magazine weapon whose rounds are short of a full magazine and no reload is already running.
    Binding bind_reload{"R", ""};
    // Cycles first person and the enabled third-person ports live, mid-life (no respawn); from
    // side it enters the last-used mouselook view (default the lowest enabled port). 3D only.
    Binding bind_toggle_view{"C", ""};
    // Toggles side <-> the last-used mouselook view (third/first) live.
    // (Pressing it again is also meant to flip the side view between the 2D
    // and 3D render backends -- blocked on the runtime backend swap, see
    // ISSUE 26-07-19-00.) Unbound by default.
    Binding bind_toggle_slice_view{"", ""};
    // Direct view keys: first person and third-person ports 1..3, even a
    // port disabled in bind_toggle_view's cycle. Unbound by default.
    Binding bind_view_first{"", ""};
    Binding bind_view_third_1{"", ""};
    Binding bind_view_third_2{"", ""};
    Binding bind_view_third_3{"", ""};
    // Selects the n-th OCCUPIED non-melee slot of the current loadout (sidearm, small, medium,
    // large order, skipping empties; unbound/game/loadout.hpp's nthWeaponSlot) -- not a fixed
    // inventory
    // index, so a light suit's key 2 and a heavy suit's key 2 can name different weapon
    // categories.
    Binding bind_weapon_slot_1{"1", "Delete"};
    Binding bind_weapon_slot_2{"2", "End"};
    Binding bind_weapon_slot_3{"3", "PageDown"};
    Binding bind_weapon_slot_4{"4", "Insert"};
    // Always selects slot 0 (the melee slot, never empty). Unbound by default.
    Binding bind_weapon_slot_melee{"", ""};
    // Reserved: the arm has no equip state yet (it is direct-use via bind_throw); the mapper
    // treats this as a no-op. Unbound by default.
    Binding bind_weapon_slot_arm{"", ""};
    Binding bind_weapon_next{"", ""};
    Binding bind_weapon_prev{"", ""};
    Binding bind_weapon_last{"Q", ""};
    // FOV keys (shell/fov_input.hpp): hold_in/out are levels (release returns to the stepped
    // value); step/min/max/reset are presses. The unbound mouse wheel steps the FOV in first
    // person without any binding. Hold-in defaults to the first thumb button as second binding,
    // aim-down-sights style.
    Binding bind_fov_hold_in{"", "Mouse X1"};
    Binding bind_fov_hold_out{"", ""};
    Binding bind_fov_step_in{"", ""};
    Binding bind_fov_step_out{"", ""};
    Binding bind_fov_min{"", ""};
    Binding bind_fov_max{"", ""};
    Binding bind_fov_reset{"", ""};
    // Left Alt shows the own 2 s trajectory tube, the middle mouse button shines the marker laser.
    // Both are held keys unless their toggle below turns them into press-to-toggle.
    Binding bind_trajectory_preview{"Left Alt", ""};
    Binding bind_marker_laser{"Mouse Middle", ""};
    bool trajectory_preview_toggle = false;
    bool marker_laser_toggle = false;
    // Whether the melee key toggles the speed lance or the buckler (one press raises, the next
    // lowers; the latch clears when the weapon drops) instead of holding it out while held.
    bool melee_deploy_toggle = false;
    // Whether the down action (elemental bind_down, or bind_ski_down while
    // jetting) thrusts downward; off leaves ski/attach engagement itself
    // untouched.
    bool jet_down_enabled = true;
    // The ski action (bind_ski, or bind_ski_down) with forward held also
    // engages attachment, so ski and forward ride a wall; ski alone never
    // attaches.
    bool attach_with_ski = true;
    // A held movement direction into a nearby face engages attachment with
    // no key at all.
    bool attach_with_direction = false;
    // "hold" (the default): attach_held tracks the engage signal directly. "toggle": the engage
    // signal's rising edge flips a latch that also clears itself the moment the ego stops being
    // attached (input/keymap.hpp's KeyMapper). These are the only values: any other value,
    // "side" included, warns as a bad value and keeps the default "hold".
    std::string attach_mode = "hold";
    // How large a window between two jet-key presses still counts as a
    // double-tap (triggering a dash), milliseconds.
    int dash_double_tap_ms = 300;
    // Whether a dash double-tap fires while the ego carries the flag -- a dash overcharges its
    // carrier, which drops the flag, so off (the default) suppresses the
    // dash entirely while holding a flag rather than surprise-dropping it.
    bool dash_while_carrying = false;
    // Opens/closes the in-game settings menu (app/config_menu.hpp). While
    // open, gameplay input and mouselook capture are suppressed.
    Binding bind_open_menu{"Escape", ""};
    // "Die and re-pick": kills the ego (server-authoritatively, an ordinary
    // death) and opens the map-select screen bind_map opens, at whichever join
    // step is then owed. With no body it only opens the screen.
    Binding bind_respawn{"K", ""};
    // Opens the SAME map-select screen while alive and playing, WITHOUT killing
    // the ego: confirming there updates the NEXT spawn point/loadout (and
    // re-broadcasts the spawn marker) and returns to play -- it never publishes
    // a respawn. Distinct from bind_respawn, which is the death/respawn path.
    Binding bind_map{"M", "F1"};
    // Opens/closes the in-game loadout screen (app/loadout_screen.hpp): from play or the map
    // screen, edit/select one of the nine named loadouts. While open, gameplay input and
    // mouselook capture are suppressed exactly as the settings menu's are.
    Binding bind_loadout_screen{"L", "F2"};
    // Cycles the end-of-match summary screen (app/match_summary_screen.hpp): closed -> focused,
    // passive -> focused, focused -> closed. While focused, gameplay input and mouselook capture
    // are suppressed as the loadout screen's are; during a highlight replay it leaves the replay.
    Binding bind_match_summary{"N", ""};
    // Opens the chat input (all-chat). While it owns the keyboard, gameplay
    // input and mouselook capture are suppressed exactly as the settings menu
    // does; Escape cancels without sending.
    Binding bind_chat{"Y", ""};
    // The same input, addressed to your own team only.
    Binding bind_chat_team{"U", ""};
    // Opens the voice-command menu (ui/voice_menu.hpp) in play; its letters then select a
    // category and a line.
    Binding bind_voice_menu{"V", ""};
    // The voice menu's 3x5 key grid (ui/voice_menu.hpp): top row Q-T, middle A-G, bottom Z-B by
    // default; the menu names its entries by these positions, so rebinding moves an entry to
    // another key.
    Binding bind_voice_top_1{"Q", ""};
    Binding bind_voice_top_2{"W", ""};
    Binding bind_voice_top_3{"E", ""};
    Binding bind_voice_top_4{"R", ""};
    Binding bind_voice_top_5{"T", ""};
    Binding bind_voice_mid_1{"A", ""};
    Binding bind_voice_mid_2{"S", ""};
    Binding bind_voice_mid_3{"D", ""};
    Binding bind_voice_mid_4{"F", ""};
    Binding bind_voice_mid_5{"G", ""};
    Binding bind_voice_bot_1{"Z", ""};
    Binding bind_voice_bot_2{"X", ""};
    Binding bind_voice_bot_3{"C", ""};
    Binding bind_voice_bot_4{"V", ""};
    Binding bind_voice_bot_5{"B", ""};
    Binding bind_screenshot{"PrintScreen", "P"};
    /// The development time scale of a local session (faster / slower by
    /// 5 %, reset to 100 %, pause toggle). Only the bindings are config; the scale itself is not.
    Binding bind_time_faster{"Keypad +", ""};
    Binding bind_time_slower{"Keypad -", ""};
    Binding bind_time_reset{"Keypad *", ""};
    Binding bind_time_pause{"Keypad /", ""};
    // Start/stop replay recording (local play, listen host and joined client), and save the
    // in-memory last-minute ring (needs replay_ring).
    Binding bind_replay_record{"F9", ""};
    Binding bind_replay_save_ring{"F10", ""};
    // Jumps while a replay plays (`--replay FILE`; read only then). Back and
    // forward jump 5 s, 30 s with either Shift held; start and end jump to the recording's ends.
    // The playback speed keys are the four bind_time_* bindings above.
    Binding bind_replay_back{"Left", ""};
    Binding bind_replay_forward{"Right", ""};
    Binding bind_replay_start{"Home", ""};
    Binding bind_replay_end{"End", ""};
    // Spectator and replay camera keys (read only while spectating or in a
    // replay). Shift with one of the first five flies to the target instead of cutting.
    Binding bind_spec_next_team_1{"Keypad 1", ""};
    Binding bind_spec_next_team_2{"Keypad 2", ""};
    Binding bind_spec_prev_team_1{"Keypad 4", ""};
    Binding bind_spec_prev_team_2{"Keypad 5", ""};
    Binding bind_spec_top_view{"Keypad 0", ""};
    Binding bind_spec_first_person{"Keypad .", ""};
    Binding bind_spec_third_person{"Keypad 3", ""};
    Binding bind_spec_freelook{"Keypad 6", ""};
    Binding bind_spec_toggle_free{"F6", ""};
    Binding bind_spec_next{"F7", ""};
    Binding bind_spec_slower{"Q", ""};
    Binding bind_spec_faster{"E", ""};
    Binding bind_spec_pause{"X", ""};
    Binding bind_spec_speed_reset{"Z", ""};
    Binding bind_spec_hud{"R", ""};
    Binding bind_spec_fly_boost{"Left Alt", ""};
    // Pick saved loadout i for the next spawn while alive
    // and on the map screen. Inert while spectating or watching (Spectate), in a replay or live
    // rewind, and in the kill-cam: there the spectator camera keys and the playback keys above own
    // the keypad, so one press never does both.
    Binding bind_loadout_1{"Keypad 1", ""};
    Binding bind_loadout_2{"Keypad 2", ""};
    Binding bind_loadout_3{"Keypad 3", ""};
    Binding bind_loadout_4{"Keypad 4", ""};
    Binding bind_loadout_5{"Keypad 5", ""};
    Binding bind_loadout_6{"Keypad 6", ""};
    Binding bind_loadout_7{"Keypad 7", ""};
    Binding bind_loadout_8{"Keypad 8", ""};
    Binding bind_loadout_9{"Keypad 9", ""};

    // -- Screenshots --
    std::string screenshot_dir = "screenshots";

    // -- HUD layout --
    // Up to 64 HUD element lines (src/unbound/render/hud_layout.hpp's grammar: one `type=...
    // anchor=... offset=...` line per element, order = draw order, an empty line = no element), the
    // `hud` domain's whole surface. The running game re-reads its active `.hud.cfg` file about once
    // a second and reparses it into a render::HudLayout (shell:hot_reload's updateHotReload); a
    // line that fails to parse contributes an error and no element. hud_element_1..29 default to
    // render::defaultHudLines()'s layout, which is configs/default.hud.cfg's, SPELLED OUT
    // INDEPENDENTLY here (this module stays free of a `render` dependency, world only) -- same
    // reasoning as the loadout defaults below matching unbound/game/loadout.hpp's defaultLoadout
    // without including it. hud_element_26..29 draw only while the HUD shows a followed player
    // (`when=follow`): that player's team list, and a short timeline, transport and speed dial
    // between the right speed bar and the weapons box. hud_element_30..64 are empty (no element)
    // until the user (or the browser panel) adds more.
    std::string hud_element_1 = "type=ping name=ping anchor=top-left offset=284,8";
    std::string hud_element_2 = "type=fps name=fps anchor=top-left offset=204,8";
    std::string hud_element_3 =
        "type=panel name=status_box group=status anchor=bottom-left offset=8,-8 size=216,112 "
        "bg=#00000070 border=1 team_border=1 team_bg=1";
    std::string hud_element_4 =
        "type=bar name=shield group=status anchor=bottom-left offset=16,-80 size=200,12 "
        "stat=shield";
    std::string hud_element_5 =
        "type=bar name=health group=status anchor=bottom-left offset=16,-48 size=200,12 "
        "stat=health";
    std::string hud_element_6 =
        "type=bar name=energy group=status anchor=bottom-left offset=16,-16 size=200,12 "
        "stat=energy";
    std::string hud_element_7 =
        "type=bar name=speed_l anchor=left offset=8,0 size=28,138 orientation=v stat=speed";
    std::string hud_element_8 =
        "type=bar name=speed_r anchor=right offset=-8,0 size=28,138 orientation=v stat=speed";
    std::string hud_element_9 =
        "type=panel name=weapons_box group=weapons anchor=bottom-right offset=-8,-8 size=216,176 "
        "bg=#00000070 border=1 team_border=1 team_bg=1";
    std::string hud_element_10 =
        "type=weapons name=weapons group=weapons anchor=bottom-right offset=-16,-16 size=200,160";
    std::string hud_element_11 = "type=chat name=chat anchor=top-left offset=52,204 size=344,240";
    std::string hud_element_12 =
        "type=crosshair name=crosshair anchor=center offset=0,0 file=default";
    std::string hud_element_13 =
        "type=debug_vectors name=debug_vectors enabled=0 anchor=right offset=-52,0 size=160,160";
    std::string hud_element_14 =
        "type=minimap name=minimap anchor=top-left offset=8,8 size=180,180 bg=#00000080 border=1 "
        "team_border=1 team_bg=1 range=2000 terrain=1 shots=1 heading_up=0";
    std::string hud_element_15 =
        "type=keymap name=keys anchor=bottom offset=0,-60 size=414,92 set=auto";
    std::string hud_element_16 =
        "type=score name=score anchor=top offset=0,8 size=440,56 bg=#00000070 border=1 "
        "team_border=1 team_bg=1";
    std::string hud_element_17 =
        "type=compass name=compass anchor=bottom offset=0,-8 size=800,36 bg=#00000070 border=1 "
        "team_border=1 team_bg=1";
    std::string hud_element_18 = "type=announce name=announce anchor=top offset=0,200 font=20";
    std::string hud_element_19 =
        "type=eventlog name=eventlog anchor=top-right offset=-8,8 size=396,252 font=13";
    std::string hud_element_20 =
        "type=voice_menu name=voice_menu anchor=bottom-left offset=8,-136 size=408,124 "
        "bg=#00000070 border=1 team_border=1 team_bg=1";
    std::string hud_element_21 =
        "type=voice_timers name=timers_o anchor=top pivot=top-right offset=-8,80 size=220,40 "
        "timers=offense "
        "bg=#00000070 border=1 team_border=1 team_bg=1 font=13";
    std::string hud_element_22 =
        "type=voice_timers name=timers_d anchor=top pivot=top-left offset=8,80 size=220,40 "
        "timers=defense "
        "bg=#00000070 border=1 team_border=1 team_bg=1 font=13";
    std::string hud_element_23 =
        "type=queue name=queue anchor=top pivot=top-right offset=-228,36 size=208,28 "
        "bg=#00000070 font=13";
    std::string hud_element_24 = "type=banner name=banner anchor=top offset=0,260 font=26";
    std::string hud_element_25 = "type=match_strip name=match_strip anchor=top offset=0,72";
    std::string hud_element_26 =
        "type=player_list name=pov_team when=follow anchor=right offset=-44,-5.5 size=300,173 "
        "team=follow bg=#00000070 border=1 team_border=1 team_bg=1 font=12";
    std::string hud_element_27 =
        "type=timeline name=pov_timeline when=follow anchor=bottom-right offset=-86,-256 "
        "size=276,18 font=11";
    std::string hud_element_28 =
        "type=transport name=pov_transport when=follow anchor=bottom-right offset=-264,-224 "
        "size=140,28 font=11";
    std::string hud_element_29 =
        "type=speed_dial name=pov_speed when=follow anchor=bottom-right offset=-44,-224 "
        "size=212,28";
    std::string hud_element_30;
    std::string hud_element_31;
    std::string hud_element_32;
    std::string hud_element_33;
    std::string hud_element_34;
    std::string hud_element_35;
    std::string hud_element_36;
    std::string hud_element_37;
    std::string hud_element_38;
    std::string hud_element_39;
    std::string hud_element_40;
    std::string hud_element_41;
    std::string hud_element_42;
    std::string hud_element_43;
    std::string hud_element_44;
    std::string hud_element_45;
    std::string hud_element_46;
    std::string hud_element_47;
    std::string hud_element_48;
    std::string hud_element_49;
    std::string hud_element_50;
    std::string hud_element_51;
    std::string hud_element_52;
    std::string hud_element_53;
    std::string hud_element_54;
    std::string hud_element_55;
    std::string hud_element_56;
    std::string hud_element_57;
    std::string hud_element_58;
    std::string hud_element_59;
    std::string hud_element_60;
    std::string hud_element_61;
    std::string hud_element_62;
    std::string hud_element_63;
    std::string hud_element_64;

    // The spectator layout, the same grammar and re-read as hud_element_*, used
    // while watching (usesSpectatorCameras) or in a replay. The top (score, eventlog, minimap,
    // queue line, round banner, match strip, ping, fps: 1, 4, 6, 14, 15, 16, 26, 27) is the player
    // layout's, line for line. 2 and 3 are the two team lists, 21..24 each team's O and D voice
    // timers under its list. The followed player's status box with its three bars (7, 8, 9, 17),
    // weapons box (19, 20) and speed bar (18) stand under the left list and draw only while a
    // player is followed; the chat (5) stands on the right. While the followed player is on team 2
    // both change sides (`mirror=follow`). 10, 11 and 12 are the replay speed dial, transport and
    // timeline at the bottom centre, 25 the voice menu above them. 13 is the crosshair (its `file=`
    // is required by the grammar but unused: the set drawn is the one the player layout's crosshair
    // names), drawn only in a first-person follow (HudState::crosshair_hud). 28..64 are empty.
    std::string spectator_element_1 =
        "type=score name=score anchor=top offset=0,8 size=440,56 bg=#00000070 border=1 "
        "team_border=1 team_bg=1";
    std::string spectator_element_2 =
        "type=player_list name=team1 anchor=top-left offset=8,268 size=380,180 team=1 "
        "bg=#00000070 border=1 team_border=1 team_bg=1 font=12";
    std::string spectator_element_3 =
        "type=player_list name=team2 anchor=top-right offset=-8,268 size=380,180 team=2 "
        "bg=#00000070 border=1 team_border=1 team_bg=1 font=12";
    std::string spectator_element_4 =
        "type=eventlog name=eventlog anchor=top-right offset=-8,8 size=396,252 font=13";
    std::string spectator_element_5 =
        "type=chat name=chat mirror=follow anchor=bottom-right offset=-8,-8 size=320,208";
    std::string spectator_element_6 =
        "type=minimap name=minimap anchor=top-left offset=8,8 size=180,180 bg=#00000080 border=1 "
        "team_border=1 team_bg=1 range=2000 terrain=1 shots=1 heading_up=0";
    std::string spectator_element_7 =
        "type=panel name=status_box group=status when=follow mirror=follow anchor=bottom-left "
        "offset=8,-146 size=135,70 bg=#00000070 border=1 team_border=1 team_bg=1";
    std::string spectator_element_8 =
        "type=bar name=shield group=status when=follow mirror=follow anchor=bottom-left "
        "offset=13,-191 size=125,7.5 font=10 stat=shield";
    std::string spectator_element_9 =
        "type=bar name=health group=status when=follow mirror=follow anchor=bottom-left "
        "offset=13,-171 size=125,7.5 font=10 stat=health";
    std::string spectator_element_10 =
        "type=speed_dial name=speed anchor=bottom offset=124,-44 size=220,44";
    std::string spectator_element_11 =
        "type=transport name=transport anchor=bottom offset=-114,-57 size=240,36";
    std::string spectator_element_12 =
        "type=timeline name=timeline anchor=bottom offset=0,-8 size=488,28 font=14";
    std::string spectator_element_13 =
        "type=crosshair name=crosshair anchor=center offset=0,0 file=default";
    // ISSUE 26-12-06-18 the queue line is clipped for names longer than about four characters
    std::string spectator_element_14 =
        "type=queue name=queue anchor=top pivot=top-right offset=-228,36 size=208,28 "
        "bg=#00000070 font=13";
    std::string spectator_element_15 = "type=banner name=banner anchor=top offset=0,260 font=26";
    std::string spectator_element_16 = "type=match_strip name=match_strip anchor=top offset=0,72";
    std::string spectator_element_17 =
        "type=bar name=energy group=status when=follow mirror=follow anchor=bottom-left "
        "offset=13,-151 size=125,7.5 font=10 stat=energy";
    std::string spectator_element_18 =
        "type=bar name=speed_bar when=follow mirror=follow anchor=bottom-left offset=151,-20 "
        "size=28,184 font=10 orientation=v stat=speed";
    std::string spectator_element_19 =
        "type=panel name=weapons_box group=weapons when=follow mirror=follow anchor=bottom-left "
        "offset=8,-8 size=135,130 bg=#00000070 border=1 team_border=1 team_bg=1";
    std::string spectator_element_20 =
        "type=weapons name=weapons group=weapons when=follow mirror=follow anchor=bottom-left "
        "offset=13,-13 size=125,120 font=10 keys=0";
    std::string spectator_element_21 =
        "type=voice_timers name=team1_o anchor=top-left offset=8,456 size=212,40 timers=offense "
        "team=1 bg=#00000070 border=1 team_border=1 team_bg=1 font=11";
    std::string spectator_element_22 =
        "type=voice_timers name=team1_d anchor=top-left offset=228,456 size=160,40 "
        "timers=defense team=1 bg=#00000070 border=1 team_border=1 team_bg=1 font=11";
    std::string spectator_element_23 =
        "type=voice_timers name=team2_o anchor=top-right offset=-176,456 size=212,40 "
        "timers=offense team=2 bg=#00000070 border=1 team_border=1 team_bg=1 font=11";
    std::string spectator_element_24 =
        "type=voice_timers name=team2_d anchor=top-right offset=-8,456 size=160,40 "
        "timers=defense team=2 bg=#00000070 border=1 team_border=1 team_bg=1 font=11";
    std::string spectator_element_25 =
        "type=voice_menu name=voice_menu anchor=bottom offset=0,-101 size=408,124 bg=#00000070 "
        "border=1 team_border=1 team_bg=1";
    std::string spectator_element_26 = "type=ping name=ping anchor=top-left offset=284,8";
    std::string spectator_element_27 = "type=fps name=fps anchor=top-left offset=204,8";
    std::string spectator_element_28;
    std::string spectator_element_29;
    std::string spectator_element_30;
    std::string spectator_element_31;
    std::string spectator_element_32;
    std::string spectator_element_33;
    std::string spectator_element_34;
    std::string spectator_element_35;
    std::string spectator_element_36;
    std::string spectator_element_37;
    std::string spectator_element_38;
    std::string spectator_element_39;
    std::string spectator_element_40;
    std::string spectator_element_41;
    std::string spectator_element_42;
    std::string spectator_element_43;
    std::string spectator_element_44;
    std::string spectator_element_45;
    std::string spectator_element_46;
    std::string spectator_element_47;
    std::string spectator_element_48;
    std::string spectator_element_49;
    std::string spectator_element_50;
    std::string spectator_element_51;
    std::string spectator_element_52;
    std::string spectator_element_53;
    std::string spectator_element_54;
    std::string spectator_element_55;
    std::string spectator_element_56;
    std::string spectator_element_57;
    std::string spectator_element_58;
    std::string spectator_element_59;
    std::string spectator_element_60;
    std::string spectator_element_61;
    std::string spectator_element_62;
    std::string spectator_element_63;
    std::string spectator_element_64;

    // -- Loadouts --
    // Nine named loadouts (bind_loadout_screen, default L; keys 1-9 pick one on the map screen
    // or inside that screen). Stored here as plain WEAPON/SUIT NAMES rather than game types --
    // this module stays free of a dependency on unbound/game/loadout.hpp -- and mapped
    // onto unbound/game/loadout.hpp's Loadout by the config:loadout_config bridge. Suit
    // choices
    // are "light"/"medium"/"heavy"; weapon_1..4 are the four numbered POSITIONS (a position carries
    // no size of its own; what a suit may carry is a per-suit
    // capacity count, unbound/game/loadout.hpp's `capacityHolds`), each offering the SAME choice
    // list:
    // "none" plus every weapon's lowercase snake_case config token
    // (unbound/common/weapon/weapon_table.hpp's
    // weapon::name, e.g. "disc_launcher_s" -- NOT the capitalized display name a screen or a
    // form label shows), filled at startup by config/loadout_config.hpp's installLoadoutChoices
    // (this struct's own defaults below are spelled out independently of that fill, matching
    // unbound/game/loadout.hpp's
    // defaultLoadout for 1-3, the light loadout for 4-9). `melee` is
    // the melee slot's own token, "sword" (the default sword), "shock_baton", "speed_lance" or
    // "buckler" --
    // the choice list
    // ("sword" plus every OTHER weapon whose own catalogue category is melee, filled by
    // installLoadoutChoices the same way as the four hand slots) grows automatically with any
    // future melee-category weapon; an unrecognized/missing token reads as "none" through
    // `weapon::weaponFromName`, which `sanitizeLoadout` then repairs back to the blade (the melee
    // slot may never sit empty). grenade_chassis/grenade_payload are
    // the arm throwable's behavior and payload (unbound/game/loadout.hpp's armThrowFromNames) and
    // arm_item is what the arm currently holds (unbound/game/arm_item.hpp's ArmItem): unlike the
    // suit/weapon-slot fields, their choices are the fixed literal tokens
    // "impact|bouncy|sticky|mine|ground_mine", "explosive|impulse|shock" and
    // "grenade|protector|weapon|grapple" (config stays physics-free without needing
    // installLoadoutChoices for these two fields -- see game_config_fields.cpp), defaulting to
    // "bouncy"/"explosive"/"grenade" (today's plain grenade). arm_weapon is
    // the arm-slot weapon's own token when arm_item == "weapon"
    // (`none` plus every weapon whose own category fits `InventorySlot::k_arm`, filled by
    // installLoadoutChoices like the four hand slots -- see config/loadout_config.hpp), read only
    // when arm_item == "weapon"; defaults to "none" (sanitizeLoadout repairs a "weapon" arm_item
    // with an empty arm slot to the railgun).
    std::string loadout_1_name = "Light";
    std::string loadout_1_suit = "light";
    std::string loadout_1_melee = "sword";
    std::string loadout_1_weapon_1 = "pistol";
    std::string loadout_1_weapon_2 = "disc_launcher_s";
    std::string loadout_1_weapon_3 = "none";
    std::string loadout_1_weapon_4 = "none";
    std::string loadout_1_grenade_chassis = "bouncy";
    std::string loadout_1_grenade_payload = "explosive";
    std::string loadout_1_arm_item = "grenade";
    std::string loadout_1_arm_weapon = "none";
    std::string loadout_2_name = "Medium";
    std::string loadout_2_suit = "medium";
    std::string loadout_2_melee = "sword";
    std::string loadout_2_weapon_1 = "pistol";
    std::string loadout_2_weapon_2 = "chaingun_s";
    std::string loadout_2_weapon_3 = "disc_launcher_m";
    std::string loadout_2_weapon_4 = "none";
    std::string loadout_2_grenade_chassis = "bouncy";
    std::string loadout_2_grenade_payload = "explosive";
    std::string loadout_2_arm_item = "grenade";
    std::string loadout_2_arm_weapon = "none";
    std::string loadout_3_name = "Heavy";
    std::string loadout_3_suit = "heavy";
    std::string loadout_3_melee = "sword";
    std::string loadout_3_weapon_1 = "shotgun";
    std::string loadout_3_weapon_2 = "chaingun_s";
    std::string loadout_3_weapon_3 = "disc_launcher_m";
    std::string loadout_3_weapon_4 = "mortar";
    std::string loadout_3_grenade_chassis = "bouncy";
    std::string loadout_3_grenade_payload = "explosive";
    std::string loadout_3_arm_item = "grenade";
    std::string loadout_3_arm_weapon = "none";
    std::string loadout_4_name = "Loadout 4";
    std::string loadout_4_suit = "light";
    std::string loadout_4_melee = "sword";
    std::string loadout_4_weapon_1 = "pistol";
    std::string loadout_4_weapon_2 = "disc_launcher_s";
    std::string loadout_4_weapon_3 = "none";
    std::string loadout_4_weapon_4 = "none";
    std::string loadout_4_grenade_chassis = "bouncy";
    std::string loadout_4_grenade_payload = "explosive";
    std::string loadout_4_arm_item = "grenade";
    std::string loadout_4_arm_weapon = "none";
    std::string loadout_5_name = "Loadout 5";
    std::string loadout_5_suit = "light";
    std::string loadout_5_melee = "sword";
    std::string loadout_5_weapon_1 = "pistol";
    std::string loadout_5_weapon_2 = "disc_launcher_s";
    std::string loadout_5_weapon_3 = "none";
    std::string loadout_5_weapon_4 = "none";
    std::string loadout_5_grenade_chassis = "bouncy";
    std::string loadout_5_grenade_payload = "explosive";
    std::string loadout_5_arm_item = "grenade";
    std::string loadout_5_arm_weapon = "none";
    std::string loadout_6_name = "Loadout 6";
    std::string loadout_6_suit = "light";
    std::string loadout_6_melee = "sword";
    std::string loadout_6_weapon_1 = "pistol";
    std::string loadout_6_weapon_2 = "disc_launcher_s";
    std::string loadout_6_weapon_3 = "none";
    std::string loadout_6_weapon_4 = "none";
    std::string loadout_6_grenade_chassis = "bouncy";
    std::string loadout_6_grenade_payload = "explosive";
    std::string loadout_6_arm_item = "grenade";
    std::string loadout_6_arm_weapon = "none";
    std::string loadout_7_name = "Loadout 7";
    std::string loadout_7_suit = "light";
    std::string loadout_7_melee = "sword";
    std::string loadout_7_weapon_1 = "pistol";
    std::string loadout_7_weapon_2 = "disc_launcher_s";
    std::string loadout_7_weapon_3 = "none";
    std::string loadout_7_weapon_4 = "none";
    std::string loadout_7_grenade_chassis = "bouncy";
    std::string loadout_7_grenade_payload = "explosive";
    std::string loadout_7_arm_item = "grenade";
    std::string loadout_7_arm_weapon = "none";
    std::string loadout_8_name = "Loadout 8";
    std::string loadout_8_suit = "light";
    std::string loadout_8_melee = "sword";
    std::string loadout_8_weapon_1 = "pistol";
    std::string loadout_8_weapon_2 = "disc_launcher_s";
    std::string loadout_8_weapon_3 = "none";
    std::string loadout_8_weapon_4 = "none";
    std::string loadout_8_grenade_chassis = "bouncy";
    std::string loadout_8_grenade_payload = "explosive";
    std::string loadout_8_arm_item = "grenade";
    std::string loadout_8_arm_weapon = "none";
    std::string loadout_9_name = "Loadout 9";
    std::string loadout_9_suit = "light";
    std::string loadout_9_melee = "sword";
    std::string loadout_9_weapon_1 = "pistol";
    std::string loadout_9_weapon_2 = "disc_launcher_s";
    std::string loadout_9_weapon_3 = "none";
    std::string loadout_9_weapon_4 = "none";
    std::string loadout_9_grenade_chassis = "bouncy";
    std::string loadout_9_grenade_payload = "explosive";
    std::string loadout_9_arm_item = "grenade";
    std::string loadout_9_arm_weapon = "none";
};

/// \brief Parses `key = value` lines ('#' comments, blank lines ignored) into a `GameConfig`.
/// \detail Unknown keys and malformed values (including an IntField value outside its [min, max])
///   leave the default in place and append a human-readable note to `warnings` (if given), one
///   note per offending line -- a config typo must never take the game down.
GameConfig parseGameConfig(std::string const& text, std::vector<std::string>* warnings = nullptr);

/// \brief The canonical text form of `config` (comments included).
/// \detail What a fresh config file is seeded with, and what GET /config serves.
std::string serializeGameConfig(GameConfig const& config);

/// \brief A machine-readable description of every field (key/section/kind/constraints/default) as
///   JSON.
/// \detail Generated from the same descriptor table `parseGameConfig` and `serializeGameConfig`
///   use, one object per descriptor in table order. Served at GET /schema so the browser UI can
///   render itself instead of hardcoding field lists. After "default" an object carries, in this
///   order and each only when it applies: "hidden":true for a `hidden` field; "advanced":true for
///   an `advanced` field; "modes":[...] when `fieldAppliesToMode(key, kind)` is false for at least
///   one kind of `k_all_mode_kinds`, listing the `modeName` of every kind it is true for, in
///   `k_all_mode_kinds` order (a field every mode reads has no "modes" key); "help":"<text>" when
///   the descriptor's `help` is not empty, the text JSON-escaped (`"`, `\` and line breaks).
std::string configSchemaJson();

/// \brief `GameConfig::player_uid`'s on-disk hex text -> the 64-bit value the wire carries
///   (unbound/state/agent_identity.hpp `AgentIdentity::uid`, shell/session_datums.hpp
///   `PlayerIdentity::uid`).
/// \detail Empty or not valid hex (e.g. a hand-edited config) yields 0 -- "no stable identity" --
///   never a thrown error: a bad config value must not block a join.
[[nodiscard]] std::uint64_t parsePlayerUid(std::string const& hex);

/// \brief A fresh stable-per-player uid: 16 lowercase hex digits of a random 64-bit value
///   (`GameConfig::player_uid`).
/// \detail Not cryptographic -- it only needs to be unlikely to collide, not unguessable; the
///   server never authenticates it. Two calls never return the same value in practice, and the
///   result always parses through `parsePlayerUid` to a non-zero number unless the draw was
///   literally zero.
[[nodiscard]] std::string generatePlayerUid();

// -- Per-domain named configs (configs/<name>.<domain>.cfg) -----------------

/// \brief The match rules a server starts with: the named preset for `config.game_mode`, with
///   every explicitly-set option applied on top.
/// \detail A zero option means "keep the preset's own value" (the fields default to 0, and 0 is
///   also roam's own value everywhere), so only a deliberate non-zero overrides; friendly_fire
///   reads one way: true turns same-team damage on, false leaves the preset alone. match_limit and
///   map_time_limit_s: N > 0 overrides, -1 sets the rule to 0 (off), 0 keeps the preset.
///   suit_cap_light, suit_cap_medium, suit_cap_heavy: 0..3 set suit_cap_thirds at that suit's
///   index (0 closes the suit), -1 keeps the preset. flag_kill_holder, flag_kill_others and
///   flag_hold_score are copied into the rules of the same name for every game_mode, whatever
///   their value (0 is meaningful and never "keep the preset").
[[nodiscard]] ModeRules modeRulesFromConfig(GameConfig const& config);

/// \brief The warning a server config earns for a flag hold score that does nothing: when
///   `config.game_mode` is "tdm" and `config.flag_hold_score > 0`, the one line
///   "flag_hold_score is ignored in tdm (it scores in ffa only)"; nullopt in every other case.
/// \detail Pure. readGameConfigFromDomains (so loadGameConfigFromDomains too) and
///   loadGameConfigNamedSet append it to `warnings` (when non-null) after the server domain is
///   parsed; the loaded config is not changed.
[[nodiscard]] std::optional<std::string> flagHoldScoreWarning(GameConfig const& config);

/// \brief The domain token `section` serializes as in the schema, file suffixes and active.cfg
///   keys: "player", "game", "graphics", "sound", "hud", "input", "loadouts", "recording",
///   "server".
std::string_view configSectionName(ConfigSection section);

/// \brief The `ConfigSection` whose `configSectionName` is `name`, or `nullopt` if none matches.
std::optional<ConfigSection> configSectionFromName(std::string_view name);

/// \brief All nine sections in canonical order (player, game, graphics, sound, hud, input,
///   loadouts, recording, server).
/// \detail What a full load or seed iterates over; also the order of active.cfg lines.
std::vector<ConfigSection> const& allConfigSections();

/// \brief The result of parsing one domain's config text: the assembled `config`, plus what went
///   wrong.
struct DomainParseResult {
    GameConfig config;
    std::vector<std::string> warnings;  ///< Unknown key / bad value: kept the default.
    std::vector<std::string> errors;    ///< One per line whose key belongs to another domain.
    bool ok() const { return errors.empty(); }
};

/// \brief Parses `text` for `section`'s fields only, applied onto `base`.
/// \detail Fields outside `section` are left untouched, so one of these calls per domain,
///   chained together, assembles one full `GameConfig`. Each line whose key names a field of
///   another domain adds one entry to `errors` naming the key, its own domain's token and
///   `section`'s token, and is skipped; the in-domain lines of the same text still apply in
///   `result.config`, so an `.input.cfg` with a stray `window_width` is not ok() but keeps its
///   bindings. A key naming no
///   field at all, or a malformed value, still warns and keeps the default, same as
///   `parseGameConfig`.
DomainParseResult parseGameConfigDomain(ConfigSection section, std::string const& text,
                                        GameConfig const& base = GameConfig{});

/// \brief Serializes only `section`'s fields of `config`, same `key = value` text form as
///   `serializeGameConfig`.
std::string serializeGameConfigDomain(ConfigSection section, GameConfig const& config);

/// \brief Whether `name` matches the saved-config name grammar `[a-z0-9][a-z0-9_-]{0,31}` (matches
///   maps/*.map.ubd's convention).
bool isValidConfigName(std::string const& name);

/// \brief The on-disk file name for saved config `name` in `domain`: "<name>.<domain>.cfg".
std::string domainFileName(std::string const& name, ConfigSection domain);

/// \brief Names discovered in `dir` for `domain`.
/// \detail Files matching `*.{domain}.cfg` with a grammar-valid `<name>` (`isValidConfigName`),
///   plus "default" always included even if configs/default.<domain>.cfg hasn't been written yet.
///   Malformed filenames are skipped, never an error. Sorted, de-duplicated.
std::vector<std::string> discoverConfigNames(std::string const& dir, ConfigSection domain);

/// \brief `<name>.crosshair.cfg` -- the crosshair file a HUD layout's `type=crosshair file=<name>`
///   element refers to, next to the domain files in the config directory. Not a config domain:
///   no schema fields, no active.cfg entry.
[[nodiscard]] std::string crosshairFileName(std::string const& name);

/// \brief Every `<name>.crosshair.cfg` in `dir` with a grammar-valid `<name>`
///   (`isValidConfigName`), sorted, "default" always included even when the file is absent (the
///   same contract as discoverConfigNames); a missing `dir` yields just {"default"}.
[[nodiscard]] std::vector<std::string> discoverCrosshairNames(std::string const& dir);

/// \brief The text ensureConfigDir seeds `default.crosshair.cfg` with, spelled out here
///   independently of render::defaultCrosshairLines() (config may not depend on render; the two
///   are pinned equal by game_config_test): a `#` grammar-summary comment and a `#` example
///   comment, the four `group=default` arm lines, then each further group of
///   render::defaultCrosshairLines() in the same order (disc, shuriken, bolt, impaler, grenade,
///   mortar, railgun), each preceded by its own `#` comment line, `\n`-terminated.
[[nodiscard]] std::string_view defaultCrosshairFileText();

/// \brief The saved-config name of the shipped newcomer loadouts, configs/tutorial.loadouts.cfg.
/// \detail Only its loadouts domain exists; no other domain file of this name ships.
inline constexpr std::string_view k_tutorial_loadouts_name = "tutorial";

/// \brief The text of the shipped configs/tutorial.loadouts.cfg, spelled out here so a config
///   dir that was not copied from configs/ still has the newcomer loadouts (game_config's tests
///   pin the two equal): ensureConfigDir seeds it, and readConfigDomainFile reads it for a
///   missing tutorial.loadouts.cfg. `\n`-terminated lines.
[[nodiscard]] std::string_view tutorialLoadoutsFileText();

/// \brief The saved-config names of the shipped graphics presets, configs/<name>.graphics.cfg, in
///   rising detail order.
/// \detail Only their graphics domain exists; no other domain file of these names ships. Each is a
///   full graphics file: default.graphics.cfg's window, frame-rate and UI keys, and its own
///   drawing detail (suit_model, glow_percent, local_lights, death_debris). "high" equals
///   default.graphics.cfg apart from its comment line.
inline constexpr std::array<std::string_view, 3> k_graphics_preset_names = {"low", "medium",
                                                                            "high"};

/// \brief The text of the shipped configs/<name>.graphics.cfg for a k_graphics_preset_names
///   `name`, spelled out here so a config dir that was not copied from configs/ still has the
///   presets (default_config_files_test pins the two equal): ensureConfigDir seeds them; every
///   load reads the files. std::nullopt for any other name.
///   `\n`-terminated lines.
[[nodiscard]] std::optional<std::string_view> graphicsPresetFileText(std::string_view name);

/// \brief The text of `dir`/<name>.<domain>.cfg, or std::nullopt when that file cannot be read.
/// \detail The one exception: a missing loadouts file of k_tutorial_loadouts_name reads as
///   tutorialLoadoutsFileText(). Writes nothing.
[[nodiscard]] std::optional<std::string> readConfigDomainFile(std::string const& dir,
                                                              std::string const& name,
                                                              ConfigSection domain);

/// \brief One-time setup for `dir`.
/// \detail If `dir` doesn't exist yet: creates it and seeds `dir`/default.<domain>.cfg from schema
///   defaults, `dir`/default.crosshair.cfg (`defaultCrosshairFileText()`),
///   `dir`/tutorial.loadouts.cfg (`tutorialLoadoutsFileText()`) and every
///   `dir`/<preset>.graphics.cfg (`graphicsPresetFileText`); writes no active.cfg. If `dir` exists,
///   writes only the graphics preset files it lacks (no writer ever changes one, so an existing
///   file is never touched). Returns a one-line human-readable note, or empty if nothing was
///   written.
std::string ensureConfigDir(std::string const& dir);

/// \brief `dir`/active.cfg read back as domain -> saved-config name.
/// \detail A missing file, or a domain missing from it, resolves to "default".
std::map<ConfigSection, std::string> readActiveSelection(std::string const& dir);

/// \brief Writes `dir`/active.cfg from a full domain -> name `selection`.
void writeActiveSelection(std::string const& dir,
                          std::map<ConfigSection, std::string> const& selection);

/// \brief The `--config <name>` CLI flag's write-through: selects `name` for every domain in
///   `dir`/active.cfg (`writeActiveSelection`).
/// \detail So every path that resolves config purely off active.cfg -- the loaded session, the
///   in-game settings menu, the browser panel -- agrees on the same selection from then on. An
///   invalid `name` (`isValidConfigName`) leaves any existing active.cfg untouched and returns
///   false, so a typo can never clobber the user's prior selection.
bool writeActiveSelectionForName(std::string const& dir, std::string const& name);

/// \brief Reads every domain from `dir` into one merged `GameConfig`, each domain resolved via
///   `dir`/active.cfg. Writes nothing.
/// \detail A resolved name whose file is missing falls back to `default.<domain>.cfg`, and if
///   that's missing too, to schema defaults. An unknown key, a bad value or a key of another
///   domain warns (when `warnings` is non-null) and only that line is skipped: the rest of the
///   domain's lines apply. `player_uid` is the one the selected name's own player file holds: empty
///   when that file has none, and also when the player domain fell back to default.player.cfg,
///   whose uid belongs to default. After the server domain is parsed, `warnings` also gets
///   flagHoldScoreWarning's line and then connectionLimitWarning's for max_players and
///   max_spectators, each when there is one; the loaded values stay as configured.
[[nodiscard]] GameConfig readGameConfigFromDomains(std::string const& dir,
                                                   std::vector<std::string>* warnings = nullptr);

/// \brief readGameConfigFromDomains plus a `player_uid` that is never empty: a missing one is
///   minted and persisted.
/// \detail The k_player domain mints and persists a FRESH player_uid whenever its own file has
///   none or it falls back to default.player.cfg (rather than inheriting default's), so a
///   newly-named config gets its own stable identity from its first launch onward instead of
///   sharing default's. When the player domain resolves to the protected "default", a missing
///   uid is minted in memory for this run only and nothing is written: no default file is ever
///   written by this function.
GameConfig loadGameConfigFromDomains(std::string const& dir,
                                     std::vector<std::string>* warnings = nullptr);

/// \brief Loads every domain of the saved set `name` from `dir` (`<name>.<domain>.cfg`),
///   ignoring active.cfg.
/// \detail Each domain's text (readConfigDomainFile, so a missing tutorial.loadouts.cfg reads as
///   the shipped newcomer loadouts) is parsed onto the schema defaults with
///   parseGameConfigDomain. A domain with no text yields that domain's schema defaults (no
///   fallback to default.<domain>.cfg) and warns. An unknown key, a bad value or a key of another
///   domain warns (each parseGameConfigDomain warning and error is appended to `warnings` when
///   non-null) and only that line is skipped: the rest of the domain's lines apply. Writes nothing
///   -- unlike loadGameConfigFromDomains it never mints or persists a player_uid; `player_uid` is
///   whatever the player file holds (empty when absent). After the server domain is parsed,
///   `warnings` also gets flagHoldScoreWarning's line and then connectionLimitWarning's for
///   max_players and max_spectators, each when there is one; the loaded values stay as
///   configured.
/// \pre isValidConfigName(name).
[[nodiscard]] GameConfig loadGameConfigNamedSet(std::string const& dir, std::string const& name,
                                                std::vector<std::string>* warnings = nullptr);

/// \brief The saved-config name the game and the panel never write: "default" (the shipped
///   configs/default.*.cfg, tracked in the repository).
/// \detail No runtime path writes a default file: every writer (saveConfigDomain, the loadout
///   screen, the browser panel, installPlayerConfig, ensureNamedConfigFiles, the player_uid mint)
///   refuses or redirects the protected name. The only exception is ensureConfigDir, which seeds
///   `default.*.cfg` into a config directory that did not exist yet.
inline constexpr std::string_view k_protected_config_name = "default";

/// \brief Whether `name` is exactly k_protected_config_name ("default"; case-sensitive, so
///   "Default", "default2" and "" are not). Pure.
[[nodiscard]] bool isProtectedConfigName(std::string_view name);

/// \brief Whether `<name>.<domain>.cfg` is a shipped file that no writer taking a hand-picked name
///   may write: every domain of the protected name (isProtectedConfigName), the loadouts
///   domain of k_tutorial_loadouts_name (the set every fresh player set copies its loadouts
///   from) and the graphics domain of each k_graphics_preset_names name. Case-sensitive. Pure.
/// \detail Every such writer (saveConfigDomain, the loadout screen, the browser panel's POSTs,
///   ensureNamedConfigFiles, installPlayerConfig) refuses or redirects a read-only file; only
///   ensureConfigDir seeds them.
[[nodiscard]] bool isReadOnlyConfigFile(std::string_view name, ConfigSection domain);

/// \brief Whether `a` and `b` differ in `domain`'s fields: serializeGameConfigDomain(domain, a)
///   != serializeGameConfigDomain(domain, b). Fields of other domains are ignored. Pure.
/// \detail Comparing canonical serializations means formatting and comments of the file a config
///   was parsed from never count as a difference.
[[nodiscard]] bool domainDiffers(ConfigSection domain, GameConfig const& a, GameConfig const& b);

/// \brief `text` (a config file's `key = value` lines) with `key`'s value replaced by `value`;
///   every other line kept byte for byte.
/// \detail A line matches when it is not a `#` comment and its text before the first `=`,
///   trimmed, equals `key`. The first matching line becomes `<key> = <value>`; later matching
///   lines are dropped, so the key is set once. Without a matching line `<key> = <value>` is
///   appended as the last line. Every line of the result ends in `\n`. Pure.
[[nodiscard]] std::string withConfigKeyValue(std::string const& text, std::string_view key,
                                             std::string_view value);

/// \brief Sets one key in `dir`/<name>.<domain>.cfg and leaves every other line of the file as it
///   is (a key-level save: `withConfigKeyValue` over the file's text). Returns true when the file
///   was written.
/// \detail A read-only file (isReadOnlyConfigFile) or an invalid name (isValidConfigName) writes
///   nothing and returns false. A missing file starts from default.<domain>.cfg's text (the file
///   a load falls back to for it; empty when that is missing too), so the written file holds
///   what the load read plus the one key. `dir` is created when missing.
bool writeConfigKey(std::string const& dir, std::string const& name, ConfigSection domain,
                    std::string_view key, std::string_view value);

/// \brief Makes every domain file of `name` exist in `dir`: each missing `<name>.<domain>.cfg` is
///   written from default.<domain>.cfg's content (parsed onto the schema defaults, schema
///   defaults alone when that file is missing; loadGameConfigNamedSet(dir, "default")),
///   serialized with serializeGameConfigDomain; the player domain's player_uid is a fresh
///   generatePlayerUid() instead of default's. Existing files are never touched. Returns the
///   number of files written (0..9).
/// \detail A protected name or one failing isValidConfigName writes nothing and returns 0; a
///   read-only file (isReadOnlyConfigFile) is never written. `dir`
///   is created when missing. After it, discoverConfigNames(dir, d) contains `name` for every
///   domain d. A file that cannot be opened for writing is not counted.
int ensureNamedConfigFiles(std::string const& dir, std::string const& name);

}  // namespace unbound
