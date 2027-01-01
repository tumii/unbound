/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/frame_scene.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/hot_reload.hpp"
#include "src/unbound/shell/hud_state.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/spectator_list.hpp"

// The HUD and scene assembly of a frame: the fps window, the snapshot arrival and sub-tick
// bookkeeping, the bot suit memory, the spectator HUD's rows and its pointer (follow clicks,
// timeline scrub, speed-bar drag), the layout choice, the overview agents, the follow
// announcement, the replay label, and the HUD inputs and scene input the app turns into
// HudState and FrameScene.
namespace unbound::shell {

/// \brief How long the replay label shows SAVED after a save, in milliseconds.
inline constexpr std::int64_t k_saved_label_ms = 3000;

/// \brief The colour of the tutorial's goal box edges and of the active course letter.
inline constexpr RenderColor k_course_target_color{0.35F, 0.85F, 1.0F, 1.0F};
/// \brief The colour of a course letter whose leg is done.
inline constexpr RenderColor k_course_done_sign_color{0.0F, 0.0F, 0.0F, 1.0F};

/// \brief Which authored layout a drawn layout was resolved from: the activeHudLayout address and
///   HotReloadState::layouts_generation. The followed team and the watcher's team are not part of
///   it: element indices name the same elements for every team.
struct HudLayoutOrigin {
    render::HudLayout const* source = nullptr;
    std::uint64_t generation = 0;
    [[nodiscard]] friend bool operator==(HudLayoutOrigin const&, HudLayoutOrigin const&) = default;
};

/// \brief The HUD and scene state carried from frame to frame.
/// \todo ISSUE 26-10-17-18 The frame assembly's interim shape
/// \todo ISSUE 26-10-17-17 HUD and menu overlaps seen in the scene viewer
struct AssemblyState {
    /// Every bot's suit as last seen alive, by agent id: a pruned dead bot keeps its bot_<suit>
    /// name for the rest of the session. Never erased.
    std::unordered_map<std::uint64_t, suit::SuitType> bot_suit_memory;
    /// The overview's agent source (ego with a body, then every other agent, for a team watcher
    /// only those its team knows of), reused across frames.
    std::vector<PlayerState> overview_agents;
    /// The overview frame last assembled; FrameAssembly::hud.overview points here.
    OverviewFrame overview_frame;
    /// The minimap level assembleFrame picked last for minimap_level_agent; it is passed to
    /// overviewLevelAt as the held level only while minimap_level_agent is still the viewer, so a
    /// viewer change resets it. Both fields are empty while the minimap has no viewer. A map
    /// change does not clear them: a held level not below the new map's level count counts as
    /// none, and a lower one is kept only inside its hysteresis band on the new map.
    std::optional<std::uint32_t> minimap_level;
    /// The agent id the minimap level was last picked for (see minimap_level).
    std::optional<std::uint64_t> minimap_level_agent;
    /// The agents the spectator cameras chose from in the last assembleFrame (spectatorTargets);
    /// FrameAssembly::hud.followed points into it, so that pointer stays valid until the next
    /// assembleFrame on this state (or until this state is destroyed).
    std::vector<PlayerState> spectator_targets;
    /// The spectator player-list rows last built (the HUD's clicks hit what was drawn); for a team
    /// watcher only its own team's, for a teamless one its own and the flag carriers'.
    std::vector<render::SpectatorRow> spectator_rows;
    /// The timeline scrub in progress: the element index it drags on and the last time sent.
    std::optional<std::size_t> scrub_timeline_index;
    std::int64_t scrub_last_ns = 0;
    /// The drawn layout's origin (drawn_origin) when the timeline scrub started.
    HudLayoutOrigin scrub_timeline_origin;
    /// The speed-bar drag in progress: the speed_dial element index and the last speed sent.
    std::optional<std::size_t> scrub_speed_index;
    int scrub_last_percent = 0;
    /// The drawn layout's origin (drawn_origin) when the speed-bar drag started.
    HudLayoutOrigin scrub_speed_origin;
    int frame_count = 0;                   ///< frames counted in the current fps window
    double fps = 0.0;                      ///< the frame rate of the last full window
    std::int64_t fps_window_start_ns = 0;  ///< when the current fps window started
    /// When the shown snapshot's tick first arrived (-1 before any), and that tick in ns.
    std::int64_t snapshot_arrival_ns = -1;
    std::int64_t last_snapshot_ns = -1;
    /// The snapshot the last drawn sub-tick fraction belongs to, and that fraction.
    std::int64_t sub_tick_frac_snapshot_ns = -1;
    double last_sub_tick_frac = 0.0;
    std::uint64_t seen_replay_session = 0;   ///< replay::Status::session as last seen
    std::uint32_t seen_replay_saves = 0;     ///< replay::Status::saves as last seen
    std::int64_t replay_saved_until_ns = 0;  ///< the SAVED label shows before this time
    /// This frame: the spectator layout replaces the player layout (set by beginAssemblyFrame).
    bool spectator_hud_active = false;
    /// This frame: the session has no numbered teams (`view.team_count == 0`), so the spectator
    /// layout is the teamless one (set by beginAssemblyFrame).
    bool teamless = false;
    /// This frame: the followed agent's player layout replaces the spectator layout (set by
    /// assembleFrame; read by activeHudLayout, which sees last frame's value until assembleFrame
    /// runs).
    bool follow_hud_active = false;
    /// This frame: the team whose follow keys the drawn layout resolves and whose voice timers the
    /// player layout's boxes show: the followed agent's (set by assembleFrame right after
    /// follow_hud_active), or nullopt without a followed agent and while the player layout
    /// (follow_hud_active) draws a kill-cam or highlight.
    std::optional<std::uint8_t> followed_team;
    /// resolveFollowLayout(activeHudLayout(...), followed_team) as last built by assembleFrame,
    /// without the other numbered teams' player lists for a team watcher (see assembleFrame);
    /// what the HUD draws, hits and takes its chat and voice menu rects from. Empty before the
    /// first assembleFrame.
    render::HudLayout drawn_layout;
    /// The key drawn_layout was built for: its origin (the activeHudLayout address and the
    /// reload's layouts_generation), followed_team and the numbered team of the frame's team
    /// watcher (nullopt without one); drawn_built is false until the first build.
    HudLayoutOrigin drawn_origin;
    std::optional<std::uint8_t> drawn_team;
    std::optional<std::uint8_t> drawn_watcher_team;
    bool drawn_built = false;
    /// The spectator's HUD is hidden (bind_spec_hud); false again whenever the spectator HUD ends.
    bool hud_hidden = false;
};

/// \brief The spectator HUD pointer of one frame.
struct HudPointerInputs {
    std::optional<std::pair<float, float>> press;  ///< this frame's HudPress, in pixels
    float mouse_x = 0.0F;                          ///< the cursor's x now, in pixels (drags)
};

/// \brief What the spectator HUD pointer did.
struct HudPointerOutput {
    bool hit = false;                           ///< the press landed on a HUD action
    std::optional<std::uint64_t> follow_agent;  ///< a player-list row asks to follow this agent
};

/// \brief What the app supplies to the frame's assembly besides the module states.
/// \detail The references and pointers are app-owned and outlive the call. `ego_lock_face`
///   is the physics-derived wall face the ego's ski lock would attach to (app computes it).
struct AssemblyContext {
    GameMap const& map;                     ///< the loaded map
    OverviewLevels const& overview_levels;  ///< the map's overview grid per level
    OverviewStructureLevels const&
        overview_structures;                       ///< the map's overview structures per level
    std::vector<MapObjective> const& flag_stands;  ///< the map's flag stands
    /// The match HUD view the app built this frame (its banners need the SDL palette); null when
    /// the app fills it into the result itself.
    MatchHudView const* match = nullptr;
    std::vector<HudAnnouncement> announcements;  ///< the `announce` feed, copied to the HUD
    std::vector<HudAnnouncement> event_log;      ///< the `eventlog` feed, copied to the HUD
    Slice slice;                                 ///< the active slice
    double fov_target_deg = 90.0;                ///< this frame's FOV target (controls)
    std::int64_t tick_wall_ns = 0;               ///< wall ns per sim tick at the current time scale
    double sub_tick_frac = 0.0;                  ///< advanceSubTick's fraction this frame
    std::optional<ui::SpectatorFrame> spectator_frame;  ///< stepSpectatorCamera's result
    CameraPose top_view_pose{};  ///< the map's top view on this frame's display
    /// The death cam's pose this frame (ui::deathCamPose); nullopt without a death cam or while
    /// the player's own camera shows.
    std::optional<CameraPose> death_cam_pose;
    ActionLevels levels{};           ///< the controls' action levels this frame
    HudWeaponKeyLabels weapon_keys;  ///< the weapon keys' labels, copied to the HUD
    HudKeyLabels key_labels;         ///< the keymap element's labels, copied to the HUD
    /// The chat field is open: Tab completes there and shows no scoreboard.
    bool chat_input_open = false;
    /// A camera track holds the scoreboard open (trackScoreboardShown at the displayed recording
    ///   time, while the track drives the replay). Shows it whatever the Tab key and the chat
    ///   field, but not over the open large scoreboard.
    bool track_scoreboard = false;
    /// The large scoreboard is open (LargeScoreboardState::open): the Tab board does not show, and
    /// the rows and spectators are filled for the large one.
    bool large_scoreboard_open = false;
    /// The Tab press now held opened or closed the large scoreboard
    /// (LargeScoreboardState::tab_spent): it shows no Tab board.
    bool tab_spent = false;
    /// The window holds the mouse in relative mode this frame.
    bool relative_mouse = false;
    /// The local player's body takes this frame's fire input: ControlsOutput::input_live with a
    /// liveBody. True in every view, the side view with its free cursor included.
    bool body_takes_fire = false;
    bool modal_open = false;                     ///< settings, loadout screen or the connecting box
    ui::TutorialView const* tutorial = nullptr;  ///< null outside a tutorial
    float mouse_x = 0.0F;                        ///< the cursor's x in pixels, copied to the scene
    float mouse_y = 0.0F;                        ///< the cursor's y in pixels, copied to the scene
    double reservation_distance_mm = 0.0;        ///< the session's spawn reservation distance
    std::optional<Vec3<double>> ego_lock_face;
};

/// \brief The FrameScene fields buildFrameScene leaves default, as assembled this frame.
struct SceneOverlays {
    std::optional<Vec3<double>> ego_attach_face;
    render::SuitModel suit_model = render::SuitModel::k_body;
    render::SelfView self_view = render::SelfView::k_med;
    bool body_motion = true;
    bool death_debris = true;
    int glow_percent = 0;
    /// assembleFrame sets it to the config's `local_lights`; buildAssembledScene copies it into
    /// FrameScene::local_lights.
    int local_lights = 0;
    /// assembleFrame sets it to the config's `bounds_grid_distance_m`; buildAssembledScene copies
    /// it into FrameScene::bounds_grid_distance_m.
    int bounds_grid_distance_m = 0;
    int first_person_tilt_percent = 0;
    bool have_live_pick = false;
    Vec3d live_pick_point{};
    bool show_spawn_zones = false;
    /// The team whose zones light: the hovered team while the team panel is active, else the
    /// picking team.
    std::uint8_t spawn_zone_team = 0;
    /// The own zones draw dimmed: the exit refusal's blink off with the map active; with the map
    /// inactive always, except while a team is hovered on the active team panel.
    bool spawn_zone_own_dimmed = false;
    /// While show_spawn_zones: ui::k_map_inactive_veil_alpha with the map inactive; with it active
    /// the refused-pick veil, ui::spawnVeilAlpha(in.now_ns - funnel.spawn_veil_at_ns) *
    /// ui::k_spawn_veil_max_alpha, when spawn_veil_at_ns is set. Else 0.
    float spawn_zone_veil = 0.0F;
    /// On every screen: effectiveSpawnZoneTeam of each map.spawn_zones entry, in map order, under
    /// zoneOwnersForMap(view, map) (the authored owners when that is empty), except that a
    /// k_zone_neutral entry becomes k_zone_closed when spawn_zone_team is a numbered team,
    /// match.mode_announced holds and !modePlaysZoneFlags(match.mode): a side base nobody can
    /// capture in the running mode is not shown to a player (render3d::spawnZoneShown). Empty only
    /// for a map without spawn zones. Also colours marked structures (render/team_outline.hpp).
    std::vector<std::uint8_t> spawn_zone_effective_teams;
    /// One marker per entry of the view's spawn_markers that
    /// spawnMarkerVisibleTo(entry.team_id, pickingTeam(funnel)) accepts (roster colours and name
    /// by agent id, else grey "player"; an exclusion ring when on the picking team's side), plus
    /// the local player's own funnel.remembered_spawn (config colours and name, no ring) while not
    /// playing, when session->net_mode is k_local or the view's local.agent_id is empty (an
    /// unspawned joined client, whose own reservation the host leaves out of its list).
    std::vector<SpawnMarker> spawn_markers;
    std::vector<CourseMarker> course_markers;
    std::vector<CourseProp> course_props;
    std::vector<CourseGlow> course_glows;
    /// The sign tints of a tutorial frame, in this order: one {i, k_course_done_sign_color, false}
    /// per TutorialView::done_signs entry i (in its order), then {lit_sign,
    /// k_course_target_color, true} when the view sets lit_sign. Empty without a tutorial view.
    std::vector<SignTint> sign_tints;
    bool show_flag_markers = true;
    bool show_scoreboard = false;
    std::vector<ScoreRow> scoreboard;
    /// Who watches the match: the group under the scoreboard's teams, on the Tab board
    /// (show_scoreboard) and the large scoreboard; total 0 draws no group.
    SpectatorList spectators;
    /// The scoreboard takes mouse input: false while the window holds the mouse in relative mode,
    /// and while a click also reaches the local player's weapon.
    bool scoreboard_clickable = false;
    MatchHudView match;
};

/// \brief This frame's HUD inputs and scene input.
/// \detail `hud`'s pointers point into the AssemblyState, the HotReloadState, the session view
///   and the AssemblyContext the call read; they stay valid until the next assembleFrame or until
///   any of those changes.
struct FrameAssembly {
    app::ShellHudInputs hud;
    app::FrameSceneInput scene;
    SceneOverlays overlays;
    /// The ego's live body is part of the drawn world: it has a body and neither a kill-cam nor a
    /// highlight replay (SessionView::highlight.active) shows the recorded world.
    bool ego_in_world = false;
    /// This frame draws no HUD (AssemblyState::hud_hidden while the spectator HUD is on).
    bool hud_hidden = false;
    /// Whether this frame shows a team watcher's view: only what its side knows of.
    bool watcher = false;
    /// The K/M death prompt, when it shows (set by stepShell, never assembleFrame).
    std::optional<DeathPromptView> death_prompt;
};

/// \brief The replay label of one frame: its text ("" for none) and whether it is the SAVED phase.
struct ReplayLabelView {
    std::string text;
    bool saved = false;
};

/// \brief The state of the first frame: everything empty, the fps window starting at `now_ns`.
[[nodiscard]] AssemblyState makeAssemblyState(std::int64_t now_ns);

/// \brief The assembly's start of a frame, run once the session view is read and before the HUD
///   pointer.
/// \detail Upserts every agent of view.others into bot_suit_memory. When
/// toNanos(view.local.world_tick)
///   differs from last_snapshot_ns, snapshot_arrival_ns becomes now_ns and last_snapshot_ns
///   becomes that tick in ns; otherwise both are unchanged. Counts the frame in
///   the fps window; once now_ns - fps_window_start_ns reaches 1 s, fps becomes the count over
///   the elapsed seconds and a new window starts at now_ns. spectator_hud_active becomes true
///   while the view's local player uses the spectator cameras (ui::usesSpectatorCameras), in a
///   replay (session.replay_mode), while `death` shows a kill-cam or the death cam shows its own
///   pose (death_cam_posed; not in its own-view phase), while a highlight runs
///   (view.highlight.active), or while `debug_spectate` (F5's debug spectate,
///   CameraState::debug_spectate) is on. `death` is read as the death module left it last frame:
///   this runs before updateDeath, and the same value serves the HUD pointer and assembleFrame
///   later in the frame. hud_hidden becomes false when spectator_hud_active is false. teamless
///   becomes `view.team_count == 0`.
void beginAssemblyFrame(AssemblyState& state, SessionView const& view, ShellSession const& session,
                        DeathState const& death, bool debug_spectate, std::int64_t now_ns);

/// \brief The spectator layout this frame: `reload.teamless_spectator_hud_layout` while
///   `state.teamless`, else `reload.spectator_hud_layout`.
[[nodiscard]] render::HudLayout const& spectatorHudLayout(AssemblyState const& state,
                                                          HotReloadState const& reload);

/// \brief The authored HUD layout this frame's drawn layout is resolved from: an empty layout
///   while hud_hidden and spectator_hud_active; else `spectatorHudLayout(state, reload)` while
///   spectator_hud_active and not follow_hud_active; else the player layout.
[[nodiscard]] render::HudLayout const& activeHudLayout(AssemblyState const& state,
                                                       HotReloadState const& reload);

/// \brief The layout the HUD draws this frame: `state.drawn_layout` (see assembleFrame); before
///   the first assembleFrame, an empty layout.
[[nodiscard]] render::HudLayout const& drawnHudLayout(AssemblyState const& state);

/// \brief The spectator HUD's pointer for one frame: a press on an action and the drags in
///   progress.
/// \detail Nothing happens to a press while spectator_hud_active is false. A press is hit-tested
///   (render::spectatorHudHit) against `drawnHudLayout(state)`, the layout the last assembleFrame
///   built (the follow views' player layout included; empty, so nothing hits, when that frame's
///   HUD was hidden, even if hud_hidden has changed since), at `in.display_width` x
///   `in.display_height` (each side at least 1 px) at the press position divided by
///   `in.ui_scale` (presses and `mouse_x` are window pixels, the layout is logical), with last
///   frame's spectator_rows and the view's playback when it is active.
///   A hit sets `hit` and, by kind: k_follow sets follow_agent; k_seek issues a k_jump_to
///   PlaybackCommand and starts the timeline scrub on that element; k_jump_by, k_toggle_pause,
///   k_faster and k_slower issue the playback command of the same name, and
///   SpectatorHudActionKind::k_reset_speed issues PlaybackCommandKind::k_reset; k_set_speed issues
///   a k_set_speed command at playbackPercentAtFraction(fraction) and starts the speed-bar drag.
///   Without a press, a scrub in progress (spectator_hud_active, playback active, element index
///   inside the drawn layout) issues k_jump_to at the time under `mouse_x / in.ui_scale` when it
///   differs from the last sent, and a speed-bar drag issues k_set_speed reading `mouse_x /
///   in.ui_scale` the same way; a drag whose conditions fail ends. A drag also ends when the drawn
///   layout it started on has been replaced by one of another origin: another source layout
///   (spectator, teamless spectator, player, or the empty one of a hidden HUD) or another
///   layouts_generation. A change of only the followed team or the watcher's team, on the same
///   source and generation, keeps the drag, since the element index still names the same element.
///   spectator_rows are the ones the last assembleFrame built (the HUD hits what was drawn) and
///   spectator_hud_active the one beginAssemblyFrame set. A follow_agent is applied by stepShell to
///   the cameras (followFromHud) before the cameras' watching update.
/// \pre in.view is non-null.
HudPointerOutput updateHudPointer(AssemblyState& state, FrameInputs const& in,
                                  HudPointerInputs const& pointer, RequestState& ids,
                                  ShellRequests& requests);

/// \brief Ends the timeline scrub and the speed-bar drag at once (the left button's release, or a
///   re-parsed spectator layout).
/// \detail Not the only end: updateHudPointer ends a drag itself when the drawn layout's origin is
///   no longer the one it started on (a re-parsed player layout, a view switch between the
///   spectator and the player layout, a hidden or shown HUD).
void endHudDrags(AssemblyState& state);

/// \brief The sub-tick fraction of this frame's drawn poses.
/// \detail subTickFraction(now_ns, snapshot_arrival_ns, tick_wall_ns), raised to the last
///   fraction drawn while the snapshot is the same one (a lower time scale mid-tick never pulls
///   the poses back); the result is remembered with `snapshot_ns`.
[[nodiscard]] double advanceSubTick(AssemblyState& state, std::int64_t snapshot_ns,
                                    std::int64_t now_ns, std::int64_t tick_wall_ns);

/// \brief The display name of agent `id`: its roster name; else a live bot's
///   botDisplayName(suit); else the remembered suit's bot name (bot_suit_memory); else
///   "agent <id>".
[[nodiscard]] std::string displayName(AssemblyState const& state,
                                      std::vector<AgentIdentity> const& roster,
                                      std::vector<PlayerState> const& bots, std::uint64_t id);

/// \brief The replay REC/SAVED label of this frame.
/// \detail A status from another recording session than seen_replay_session remembers it and
///   counts its saves from 0 (seen_replay_saves = 0). Then a status whose saves count differs from
///   seen_replay_saves remembers it and shows SAVED until now_ns + k_saved_label_ms. `saved` is
///   status.saves > 0 and now_ns before that time; `text` is app::replayLabel(status, saved).
[[nodiscard]] ReplayLabelView replayLabelFor(AssemblyState& state, replay::Status const& status,
                                             std::int64_t now_ns);

/// \brief This frame's HUD inputs and scene input from the view, the module states and `context`.
/// \detail The followed agent is the one ui::followedAgent finds for cameras.spectate among
///   spectatorTargets (the ego included in debug spectate), stored in state.spectator_targets,
///   while the spectator cameras are on (spectatorCamerasOn), else none; hud.followed points into
///   state.spectator_targets and is valid until the next assembleFrame on `state`.
///   follow_hud_active is set right after that. It is true when every one of these holds:
///   spectator_hud_active; cameras.spectating and not cameras.debug_spectate; there is a followed
///   agent; context.spectator_frame is set and its follow_id is that agent's id; its view is
///   k_first or k_third. Otherwise it is false: in freelook, free fly, top view, a fly-to, debug
///   spectate, and without a spectator frame. While it is true, drawn_layout is resolved from
///   the player layout and hud.spectator_layout is false.
///   followed_team is set to the followed agent's spawn.team_id, or nullopt without a followed
///   agent and while follow_hud_active is true during a kill-cam (death.killcam_on) or a highlight
///   (view.highlight.active): the player layout then draws no `when=follow` and no `team=follow`
///   element, mirrors nothing and its voice timer boxes show every team. A kill-cam or highlight
///   in freelook draws the spectator layout and keeps the followed agent's team.
///   drawn_layout is rebuilt as resolveFollowLayout(activeHudLayout(state, reload),
///   followed_team), less the lists a team watcher does not see (below), when the key
///   (activeHudLayout's address, reload.layouts_generation, followed_team, the watcher's numbered
///   team) differs from the stored one or none is stored, and hud.layout = &state.drawn_layout. A
///   layout edited in place without a new layouts_generation is not seen.
///   While hud_hidden and spectator_hud_active are both true, hud.layout is an empty layout,
///   hud.spectator_layout is false, spectator_rows are cleared and hud.spectator_rows is null,
///   hud.follow_announcement is empty and FrameAssembly::hud_hidden is true (also during a
///   follow); otherwise FrameAssembly::hud_hidden is false.
///   While spectator_hud_active is true and follow_hud_active false (and the HUD is not
///   hidden), the frame is as before. In
///   debug spectate with the ego in the world, the scene draws the ego as any other agent:
///   scene.ego_has_body is false, the ego's state is appended to scene.bots with a roster tag (its
///   agent id, config.player_name, the configured player and effect colours and scene.ego_gender)
///   put first in
///   scene.roster, and scene.view_mode is k_third, so the follow camera never sits inside a drawn
///   ego and no first-person arms are drawn for it. The ego is in the world when it has a body and
///   no kill-cam is on. scene.ego_gender is genderFromName(config.player_gender), k_male when
///   that is nullopt. While spectator_hud_active and the HUD is not hidden (the follow
///   views included), spectator_rows are rebuilt from the agents (given as ego in the world
///   first, then every other; the rows come sorted by team, then agent id,
///   ui/spectator_rows.hpp; a team watcher keeps only its own team's rows, a teamless one its own
///   and the flag carriers', see below) with the followed agent marked, and hud.spectator_rows
///   points at them; otherwise they are cleared and hud.spectator_rows is null. overview_agents and
///   overview_frame are rebuilt the same way, the viewer being the followed agent, else the ego in
///   the world, else none, with `in.knowledge` as the source's knowledge and `*view.flags` as its
///   flags; while context.tutorial is non-null and its show_flags is false, overview_frame.flags is
///   empty (the minimap and map screen show no flags before the tutorial's grab step);
///   scene.knowledge = in.knowledge. The follow announcement shows the followed name while
///   ui::followAnnouncementAlpha of its age is above 0 and context.modal_open is false (a modal
///   screen has focus: no announcement over it). Timing: hud.fps = state.fps; scene.now_ns =
///   in.now_ns, scene.snapshot_ns = toNanos(view.local.world_tick), scene.snapshot_arrival_ns =
///   state.snapshot_arrival_ns, scene.tick_wall_ns = context.tick_wall_ns, scene.agent_frac =
///   scene.pose_frac = context.sub_tick_frac. The scene input copies the camera (no override and
///   fly_active false, then the spectator frame's override, fly_active = whether it has one, and
///   its look when set; then, while context.death_cam_pose has a value and death.killcam_on is
///   false (a kill-cam plays over the death cam), scene.camera_override = context.death_cam_pose
///   and scene.fly_active = true), the third-person rig of the followed port (third-person follow)
///   or of the mouselook view (k_third), the ego, and the view's others and world lists, for a team
///   watcher only what its team knows of them (see below). The overlays: the config's suit model,
///   self view (an unparseable `self_view` token falls back to k_med), body motion, death debris,
///   glow, local lights and tilt; the live spawn pick; the spawn zones (show_spawn_zones) off play
///   and connecting and only when the map has spawn zones (the picking team's, dimmed while the
///   exit refusal blinks off); spawn_zone_effective_teams, each spawn zone's live team (a neutral
///   one closed for a numbered spawn_zone_team in an announced mode without zone flags), on every
///   screen; spawn_zone_veil = ui::spawnVeilAlpha(in.now_ns -
///   funnel.spawn_veil_at_ns)
///   * ui::k_spawn_veil_max_alpha while show_spawn_zones and funnel.spawn_veil_at_ns is set, else 0
///   (show_spawn_zones is the only screen gate, so the veil shows on any non-play, non-connecting
///   screen of a map with spawn zones). While show_spawn_zones, with panels =
///   funnelPanelsOf(funnel, *in.session): panels.team k_active -> spawn_zone_team is
///   funnel.hovered_team, else the picking team, and spawn_zone_own_dimmed is whether no team is
///   hovered; any other !panels.map_active -> spawn_zone_own_dimmed true (the hover does not
///   count); !panels.map_active -> spawn_zone_veil is ui::k_map_inactive_veil_alpha in place of the
///   refused-pick veil; panels.map_active leaves the values above. The view's spawn markers that
///   spawnMarkerVisibleTo(entry.team_id, pickingTeam(funnel)) accepts (roster colours and name,
///   else grey "player"; an exclusion ring of reservation_distance_mm on the picking team's side)
///   plus, in local play off play, the remembered spawn in the player's colours (never filtered);
///   the tutorial's checkpoint marker in its own fixed hue, chosen so the marker never reads as a
///   team, a spawn zone or a deployable; course_props, one per context.tutorial->props entry in
///   order (empty without a tutorial): the centre copied, `suit` = the TutorialProp's suit when
///   is_suit (weapon left k_none), else `weapon` = its weapon (suit empty), outline_half_x_mm /
///   outline_half_y_mm / floor_z_mm = its half_x_mm / half_y_mm / floor_z_mm; course_glows, one per
///   context.tutorial->glows entry in order (centre, radius, and colour with alpha 1, copied; empty
///   without a tutorial); show_flag_markers, false exactly while context.tutorial is non-null and
///   its show_flags is false (true without a tutorial); the scoreboard rows (ui::scoreRowsFrom with
///   bot_suit_memory) while show_scoreboard or context.large_scoreboard_open is true, or app_mode
///   is k_birds_eye_select_spawn with panels.scoreboard_over_lower (show_scoreboard is Tab held at
///   the pump, not context.tab_spent, with the chat field closed, or track_scoreboard; always
///   false while context.large_scoreboard_open), where, while context.tutorial is non-null and its
///   show_teams is false, every row's team_id is 0 (one table); spectators, a copy of
///   `*view.spectators` while show_scoreboard or context.large_scoreboard_open, else empty (the
///   spawn screen's compact board lists nobody);
///   scoreboard_clickable, which is `!context.relative_mouse && !context.body_takes_fire` whether
///   or not the board shows; and
///   `*context.match` copied (a default MatchHudView, and hud.match null, when context.match is
///   null). The hit marker and the death prompt are not assembled here. Runs after every other
///   module's update of the frame and after the hot reload: it reads `funnel`, `death`, `cameras`
///   and `reload` as this frame left them; spectator_hud_active is the value beginAssemblyFrame
///   took from last frame's death state.
/// \detail Team watcher: `watcher` = !cameras.debug_spectate && in.knowledge &&
///   in.round_knowledge && (spectator_hud_active || death.death_cam_posed || on_spawn_map), with
///   on_spawn_map = screen.app_mode is k_birds_eye_select_spawn and the local player has no body or
///   spawnHeld(view.local). `death` is this frame's, so the first frame of a death cam is filtered
///   although spectator_hud_active is still false. FrameAssembly::watcher is its value. With it,
///   filterSceneForWatcher(*in.knowledge, *in.round_knowledge) applies to scene.bots,
///   scene.projectiles, scene.ended_rounds, scene.deployables and scene.explosions;
///   overview_agents keep only agentShownToWatcher agents and the overview frame is built from the
///   filtered projectiles, explosions and ended rounds; with a numbered watcher team w
///   (in.knowledge->side.team_id in 1..k_max_teams) spectator_rows keep only rows of team w, and
///   drawn_layout disables every enabled player_list element that, once resolved for the followed
///   team, is of a numbered team (1..render::k_hud_max_team) other than w (a team-0 list stays and
///   shows team w's rows). With a teamless watcher (in.knowledge->side.team_id 0) spectator_rows
///   keep only the row with in.knowledge->side.agent_id and those of the agents in
///   state.spectator_targets (a flag's carrier), and no list is disabled. These rules hold
///   in the follow views' player layout as in the spectator layouts. scene.rubber_patches,
///   scene.flags and scene.roster are never filtered. Without `watcher` these scene lists equal the
///   view's, plus the debug-spectate ego. scene.withheld_agents and scene.withheld_deployables are
///   `withheldFromWatcher` of the view's others and deployables; both are empty without `watcher`.
/// \detail `scene.aim_clamp` is `view.constraint.plane`.
///   The minimap: its viewer is the followed agent when there is one, else the ego when
///   ego_in_world, else none (the same viewer as the overview frame's). With a viewer, level =
///   overviewLevelAt(context.map, context.overview_levels.layers, feet x, y, z) with the feet at
///   the viewer's live.body.position (for the ego view.local.state.live.body.position) in
///   millimetres, and held = state.minimap_level when state.minimap_level_agent is the viewer's
///   agent id, else none (a viewer change resets the held level); then state.minimap_level = level
///   and state.minimap_level_agent = the viewer's id. Without a viewer, level =
///   context.overview_levels.default_level and both state fields are cleared. Then
///   hud.overview_terrain = &context.overview_levels.at(level) and
///   hud.overview_structures = &context.overview_structures.at(level). Across a map change the
///   state fields carry over as AssemblyState::minimap_level says.
/// \pre in.view, in.config and in.session are non-null; context.overview_levels was built from
///   context.map (buildOverviewLevels), so every level overviewLevelAt returns indexes it.
/// \pre With `watcher`, `in.round_knowledge->side == in.knowledge->side`.
[[nodiscard]] FrameAssembly assembleFrame(AssemblyState& state, FrameInputs const& in,
                                          AssemblyContext const& context, ScreenState const& screen,
                                          CameraState const& cameras, DeathState const& death,
                                          FunnelState const& funnel, HotReloadState const& reload);

/// \brief The FrameScene of `assembly`: app::buildFrameScene(assembly.scene, palette) with every
///   overlay field copied in.
[[nodiscard]] FrameScene buildAssembledScene(FrameAssembly const& assembly,
                                             ColorPalette const& palette);

}  // namespace unbound::shell
