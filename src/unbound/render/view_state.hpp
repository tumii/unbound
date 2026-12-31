/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/feed_glyph.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/timeline_marker.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_counts.hpp"

// The data contract between the simulation/session layer and whichever
// renderer draws it. These are plain, SDL-free value types: the session
// thread produces them (live profile, ping, per-player HUD snapshot) and a
// renderer consumes them. They live here -- not in a concrete renderer --
// so the sim/session layer depends on the *view contract*, never on a
// specific 2D/3D backend, and a renderer can be replaced without touching
// anything upstream of this header.

namespace unbound {

// Forward-declared only: renderer_api.hpp (this header's own sibling in the
// :api target) defines MatchHudView and itself includes this header, so a
// full include here would cycle. HudState only ever holds a non-owning
// pointer to it.
struct MatchHudView;

/// \brief The colour a feed line (ui/flag_announcement.hpp) draws in: neutral white, good
///   (something in the viewer's favour) green, bad (something against the viewer) red -- the same
///   three-way split as the match banner's own colour choice, one severity smaller.
enum class AnnouncementTone : std::uint8_t { k_neutral, k_good, k_bad };

// Which input mode main.cpp's event loop and render loop are in --
// gates which keys/clicks do what and which view (playing vs. the
// bird's-eye respawn picker) is drawn.
enum class AppMode {
    k_connecting,  // joiner waiting for the server's session announcement
    k_playing,
    // Bird's-eye view shown: mouse-down places the point, drag sets the heading, mouse-up
    // confirms (a plain click faces the map centre) -- one gesture, so there is no separate
    // "point chosen, waiting for the direction" mode.
    k_birds_eye_select_spawn,
};

/// \brief A replay's playback state for the playback label and the spectator HUD's timeline,
///   transport and speed dial; `active` false outside replays and live spooling. Times are
///   recording times in ns; `percent` is the playback speed (never 0 while active); `viewer` the
///   recording's viewer at `position_ns` (ReplayReader::viewerAt). A live spectator's rewind buffer
///   publishes it with `live` set: `end_ns` is then the buffer's head (the live "now"), and
///   `at_live` says the live world itself is shown (`position_ns == end_ns`, 100 %, not paused).
struct PlaybackView {
    bool active = false;
    std::string file_name;
    std::int64_t start_ns = 0;
    std::int64_t end_ns = 0;
    std::int64_t position_ns = 0;
    int percent = 100;
    bool paused = false;
    std::optional<std::uint64_t> viewer;
    bool live = false;     ///< the playback runs over a live match's buffer
    bool at_live = false;  ///< showing the live world itself (position == head)
    /// \brief Where `percent` sits on the spectator HUD's speed bar, 0 (full reverse) to 1 (full
    ///   forward): `playbackFractionOfPercent(percent)` (unbound/common/playback_speed.hpp),
    ///   written by `SessionViewBuilder::setReplayPlayback` whatever the caller passed.
    double speed_fraction = 0.5;
    /// \brief The replay file's highlights (session/timeline_markers.hpp), ordered by time; null
    ///   when none were scanned (live buffers, a scan that failed).
    std::shared_ptr<std::vector<TimelineMarker> const> markers;
};

// The client's measured round-trip time to the server, published by the
// session thread's ping/pong probe (see session/client_session.cpp) for the HUD readout.
// available=false means "no sample yet" or "not networked" -- distinct
// from an honest 0ms sample -- so the HUD can show "local" instead.
struct NetworkPing {
    bool available = false;
    double rtt_ms = 0.0;
};

/// \brief Which of the `keymap` HUD element's caps are lit this frame (render/keycaps.hpp's
///   `keymapCaps`, one field per cap).
/// \detail Lit by effect: a field is true while any held action has that cap's effect, the
///   elemental action or any composite that includes it (`app::hudKeyLevelsFromActionLevels`
///   in shell/hud_state.hpp lists the sources), so one composite can light several caps. A
///   render:api-owned mirror of input/keymap.hpp's ActionLevels, since render:api may not depend
///   on `input`.
struct HudKeyLevels {
    bool up = false;    ///< UP: jet up
    bool jump = false;  ///< JUMP
    bool down = false;  ///< DOWN: jet down
    bool ski = false;   ///< SKI
    bool jet = false;   ///< JET
    bool move_left = false;
    bool move_right = false;
    bool move_forward = false;
    bool move_back = false;
    bool fire = false;    ///< FIRE
    bool reload = false;  ///< RELOAD
    bool mark = false;    ///< MARK: the marker laser key
    /// The arm key: the throw key, or the key that selects the arm slot. No `keymap` cap reads it;
    /// the `weapons` element lights its arm row's key cap from it (render/hud.hpp).
    bool arm = false;
};

/// \brief Display names for the keys the `keymap` HUD element's caps show, one per
///   `HudKeyLevels` field.
/// \detail Filled by `app::hudKeyLabels` (shell/hud_weapon_keys.hpp) from `GameConfig`: each
///   cap names the most specialized bound binding with that cap's effect; an empty field means
///   nothing is bound and draws no key name.
struct HudKeyLabels {
    std::string up;
    std::string jump;
    std::string down;
    std::string ski;
    std::string jet;
    std::string move_left;
    std::string move_right;
    std::string move_forward;
    std::string move_back;
    std::string fire;
    std::string reload;
    std::string mark;
};

/// \brief Display names for the keys bound to weapon selection, for the `weapons` HUD element's
///   `keys=1` row labels (render/hud.cpp's `drawWeaponsElement`).
/// \detail `slot[n - 1]` (n in [1, 4]) is the key bound to `bind_weapon_slot_<n>`, which --
///   through `unbound/game/loadout.hpp`'s `nthWeaponSlot` -- selects the n-th OCCUPIED non-melee
///   inventory slot at the moment it is pressed; `drawWeaponsElement` reproduces that same
///   ranking over the current snapshot's occupied slots to know which label to show beside each
///   row. `melee`/`arm` are the DIRECT-USE bindings `bind_melee`/`bind_throw` (the keys that
///   actually swing the blade or throw the arm's item), falling back to
///   `bind_weapon_slot_melee`/`bind_weapon_slot_arm` only when the direct-use binding is itself
///   unbound (see `app::hudWeaponKeyLabels`'s own doc for the exact rule). Every field is empty
///   when its action is unbound, which draws no label at all regardless of `keys=1`. Filled by
///   `app::hudWeaponKeyLabels` (shell/hud_weapon_keys.hpp) from `GameConfig` -- HudState/render:api
///   may not depend on `config`, so app is the seam, recomputed whenever a binding changes.
struct HudWeaponKeyLabels {
    std::array<std::string, 4> slot;
    std::string melee;
    std::string arm;
};

/// \brief A plain 0-255 RGB colour -- view_state.hpp's own copy of render:api's `RenderColor`
///   (renderer_api.hpp includes THIS header, so naming `RenderColor` here would cycle; NOT the
///   same type as render/hud_layout.hpp's own, unrelated `render::HudColor`, an RGBA HUD-grammar
///   token).
struct SegmentColor {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
};

/// \brief One run of a feed line's text (the HUD-side counterpart of ui/event_log.hpp's/
///   ui/flag_announcement.hpp's `TextSegment`, resolved to an actual colour by main.cpp from the
///   roster instead of carrying an agent id).
/// \detail `color` set means "draw this run in `color`" (a player's resolved colour, a team or
///   weapon tint); `nullopt` means "draw it in the line's own tone colour" (see
///   `HudAnnouncement::tone`). `outline` set draws the run's 1 px halo in `outline` instead of
///   black (an event-log name's resolved team colour).
struct HudTextSegment {
    std::string text;
    std::optional<SegmentColor> color;
    std::optional<SegmentColor> outline;
    /// Not k_none: draw this symbol in `color` (the line's tone colour when unset) instead of
    /// text; `text` is empty. Its width is feedGlyphWidth(glyph, the line's font).
    render::FeedGlyph glyph = render::FeedGlyph::k_none;
};

/// \brief One resolved feed line for the `announce`/`eventlog` HUD elements (ui/
///   flag_announcement.hpp's FlagAnnouncement / ui/event_log.hpp's EventLogLine, aged into an
///   alpha for this frame), drawn segment by segment left to right.
struct HudAnnouncement {
    std::vector<HudTextSegment> segments;
    AnnouncementTone tone = AnnouncementTone::k_neutral;
    float alpha = 1.0f;
};

/// \brief The followed player's name announcement as the HUD draws it: the roster name and its
///   opacity this frame.
struct FollowAnnouncementView {
    std::string name;
    float alpha = 0.0f;
};

/// \brief The K/M prompt drawn while the local player is dead: "<respawn_key> Respawn <map_key>
///   Spawn select" as two key caps with their labels, and the timer line under them, centred in the
///   screen rect (`app::spawnButtonRect`).
struct DeathPromptView {
    std::string respawn_key;  ///< display name of bind_respawn's first key
    std::string map_key;      ///< display name of bind_map's first key
    std::string timer_text;   ///< app::deathPromptTimerText
    bool visible = true;      ///< false in the blink's off phase
    float x = 0.0f;           ///< the rect's left edge, screen pixels
    float y = 0.0f;           ///< the rect's top edge, screen pixels
    float width = 0.0f;
    float height = 0.0f;
};

/// \brief The Player Debug tabs.
enum class DebugPanelTab : std::uint8_t { k_player, k_timing, k_controls };

/// \brief One spot callout the minimap animates: `spotter` spotted `target` `age_ns` ago
///   (negative never occurs: shell::spotPingsFrom drops lines from the future); `color` is the
///   spotter's laser colour (sceneAgentColors(...).player), opaque.
struct HudSpotPing {
    std::uint64_t spotter = 0;
    std::uint64_t target = 0;
    std::int64_t age_ns = 0;
    Color color{255, 255, 255, 255};
};

/// \brief One voice-timer row as the HUD draws it (shell::voiceTimerRows).
struct HudVoiceTimer {
    std::uint64_t speaker = 0;
    std::string speaker_name;       ///< the roster name; may be empty
    std::string what;               ///< "back to front", "exit west", "grab", "incoming"
    std::int64_t remaining_ns = 0;  ///< end - now: > 0 counting, <= 0 after the zero
    float alpha = 1.0f;             ///< 1 until the fade, then down to 0 over the fade
    bool bright = false;            ///< drawn bold and white (the last seconds and after)
    bool blink_off = false;         ///< this blink half draws the row's text dimmed
    render::SpectatorStatus mark =
        render::SpectatorStatus::k_none;  ///< the speaker's skull or carried flag
    std::uint8_t flag_team = 0;           ///< the carried flag's team; meaningful only for k_flag
    bool operator==(HudVoiceTimer const&) const = default;
};

// Everything every HUD panel below needs, bundled so each function takes
// one parameter instead of a dozen loose ones. `snapshot` already carries
// most of it (position/velocity/armor/energy/suit_type/weapons/current_slot/
// slot_cooldown_remaining); the rest is render-loop-local state that
// has no business living on PlayerState (app_mode, the not-yet-committed
// pending_suit_type, fps, live profiles).

struct HudState {
    // Whose state the per-player panels show: the ego's own, or the agent a
    // spectator follows. False when no agent backs the HUD at all (a
    // free-flying spectator) -- those panels then draw nothing rather than
    // stale values.
    PlayerState snapshot;
    /// `snapshot`'s presentation (the hurt ring's damage direction reads it).
    AgentPresentation snapshot_presentation;
    /// `snapshot`'s force breakdown of the current tick (the `debug_vectors` element reads it).
    PlayerDebugInfo snapshot_debug;
    /// The published world tick: the clock the HUD's sim-timed cues (shield regen pulse,
    /// overcharge blink, hurt ring) read.
    TickPoint now = tickFromNanos(0);
    bool has_player_state = true;
    AppMode app_mode = AppMode::k_playing;
    suit::SuitType pending_suit_type = suit::SuitType::k_light;
    double fps = 0.0;
    /// The rate the fps overlay colors against (shell::fpsReference): the display refresh
    /// while vsync is on, else config.max_render_fps; 0 (unknown refresh) leaves it white.
    double max_fps = 240.0;
    /// \brief The main thread's live profile (main.cpp); null when not profiled (tools).
    std::shared_ptr<profile::LiveProfile const> main_profile;
    /// \brief The build stamp's first line (app/build_stamp_text.hpp's buildStampLine), drawn by
    ///   drawHudLayout right of the score panel; "" draws no first line.
    std::string build_stamp;
    /// \brief The build stamp's second line, map and mode (app/build_stamp_text.hpp's
    ///   buildStampMapLine), one line pitch below the first; "" leaves the slot blank.
    std::string build_map;
    /// \brief The build stamp's third line, the build note (app/build_stamp.hpp's buildNote), two
    ///   line pitches below the first; "" draws no third line.
    std::string build_note;
    /// The tab Player Debug forces open each frame; nullopt (the game) leaves the choice to ImGui.
    std::optional<DebugPanelTab> debug_tab;
    /// The Profile window opens expanded rather than collapsed. False in the game.
    bool profile_expanded = false;
    /// \brief The session thread's live profile (SessionView::session_profile); null when none.
    std::shared_ptr<profile::LiveProfile const> session_profile;
    /// \brief Live profiles of the client's worker threads (today: "knowledge"), in a fixed order;
    ///   null entries are never stored. Empty when none (tools).
    std::vector<std::shared_ptr<profile::LiveProfile const>> worker_profiles;
    int projectile_count = 0;
    NetworkPing ping;
    /// \brief The parsed, currently-active HUD layout (render/hud_layout.hpp), re-read from the
    ///   active `hud` config file about once a second by main.cpp; nullptr draws nothing
    ///   (drawHudLayout is a no-op). In the game: the spectator layout (`spectator_element_*`)
    ///   while the spectator HUD is on (watching, a replay, a kill-cam, a posed death cam, a
    ///   highlight, debug spectate) and no first- or third-person follow is shown; the player
    ///   layout (`hud_element_*`) in such a follow and in play; `spectator_layout` says which. The
    ///   game passes the authored layout resolved for the followed agent's team (`when=`, `mirror=`
    ///   and `team=follow`, render::resolveFollowElement): an element that does not draw is
    ///   disabled. The scene viewer passes its layout resolved the same way, for the ego's team
    ///   under `--spectator-hud` or `--pov-hud` and for no followed agent otherwise.
    ///   A non-null layout with no enabled element (`hasEnabledElement` false) is a clean picture:
    ///   neither renderer draws the world-anchored marks (debug vectors, name plates and their
    ///   vitals, knowledge markers, flag markers, the grapple no-attach mark). nullptr keeps them.
    ///   The round banner and the match strip are the layout's own `banner` and `match_strip`
    ///   elements.
    /// \detail Non-owning -- the render loop owns the HudLayout this points at and keeps it alive
    ///   at least as long as this frame's drawFrame call.
    render::HudLayout const* layout = nullptr;
    /// \brief True while `layout` is the spectator layout; false in a first- or third-person
    /// follow,
    ///   which draws the player layout.
    bool spectator_layout = false;
    /// \brief The parsed crosshair file the layout's `crosshair` element draws from
    ///   (render/hud_layout.hpp's CrosshairSet); nullptr = the `crosshair` element draws nothing.
    ///   Non-owning, like `layout`; the render loop keeps it alive through drawFrame.
    render::CrosshairSet const* crosshair = nullptr;
    /// \brief This frame's action levels, for the `keymap` element.
    HudKeyLevels keys;
    /// \brief The weapon-select key labels for the `weapons` element's `keys=1` rows (see
    ///   `HudWeaponKeyLabels`). Default-constructed (every field empty) draws no labels, same as
    ///   `keys=0`.
    HudWeaponKeyLabels weapon_keys;
    /// \brief The bound-name labels the `keymap` element's caps show (see `HudKeyLabels`).
    ///   Default-constructed (every field empty) draws no key names, same as `keys=0`.
    HudKeyLabels key_labels;
    /// \brief True before the tutorial step that opens the melee row (k_melee), so the
    ///   `weapons` element's melee row is skipped while this is set. False (the default) outside
    ///   the tutorial, where melee always shows.
    bool hide_melee_slot = false;
    /// \brief True before the tutorial step that opens the arm row (k_grenades,
    ///   tutorial/steps.hpp's `armVisibleForPhase`), so the `weapons` element's
    ///   arm/grenade row is skipped although `AgentLive::arm.item` defaults to a live grenade
    ///   regardless of phase. False (the default) outside the tutorial, where the arm row always
    ///   shows.
    bool hide_arm_slot = false;
    /// \brief Whether there is a body's worth of gameplay state to show right now (`playing &&
    ///   (ego_has_body || follow_active)`), gating every HudState.layout element type except
    ///   fps/ping in drawHudLayout. Filled by each backend's drawFrame from its FrameScene, since
    ///   HudState alone does not carry scene state.
    bool gameplay_hud = false;
    /// \brief The crosshair-family gate: playing with the ego's own body (a spectator
    ///   following a player does not qualify, unlike for `gameplay_hud`), and in the 3D backend
    ///   additionally a mouselook view (not side), not free-flying, not previewing a spawn; the 2D
    ///   backend has none of those to narrow by. Gates the `line`/`circle`/`text` element types in
    ///   drawHudLayout; `keymap` with `keymap_followed`. Implies `gameplay_hud` (a strict subset of
    ///   its gate).
    bool aim_hud = false;
    /// \brief True while `keys` holds the followed agent's recorded input in a replay
    ///   (`app::followedReplayKeys`); the `keymap` element then draws under `gameplay_hud` as well
    ///   as under `aim_hud`. False in every other frame.
    bool keymap_followed = false;
    /// \brief The `crosshair` element's own gate: `aim_hud`, or a first-person follow of another
    ///   player (a spectator's or a replay's `k_follow` camera in its first-person view), where the
    ///   crosshair shows the followed player's aim. Filled by each backend's drawFrame together
    ///   with `aim_hud`, from render/crosshair_gate.hpp: the 3D backend's `aimHudGates3d`, the 2D
    ///   backend's `aimHudGates2d` (no first-person follow, so it equals `aim_hud`).
    bool crosshair_hud = false;
    /// \brief How far below the viewport centre (negative = above) the `crosshair` element's
    ///   lines draw this frame, in pixels: the ballistic launch reading of a tilted shoulder weapon
    ///   (`render::crosshairOffsetYPx`), 0 otherwise. The 3D backend fills it from its FrameScene
    ///   (`crosshair_launch_elevation_rad`); `buildHudState` leaves it 0. The rings drawn with the
    ///   crosshair (the hurt ring) stay at the element's own centre (crosshair_anchor_override).
    float crosshair_offset_y_px = 0.0f;
    /// \brief Whether the crosshair draws its tilt marks this frame: the link from the moved
    ///   crosshair to the viewport centre and the centre tick or X (`render::crosshairTiltMarks`).
    ///   The 3D backend sets it to `crosshair_hud && scene.crosshair_launch_elevation_rad`;
    ///   `buildHudState` and the 2D backend leave it false.
    bool crosshair_tilted = false;
    /// \brief With `crosshair_tilted`: the centre mark is the out-of-reach X, not the tick. False
    ///   otherwise.
    bool crosshair_out_of_reach = false;
    /// \brief How far below the drawn crosshair centre (the anchor moved by
    ///   `crosshair_offset_y_px`) an `extend=max_range` line's end reaches before the drawer's cap
    ///   (`render::crosshairShaftEnd`), px, or nullopt (lines draw as authored). The 3D backend
    ///   sets it from `render::crosshairReachDropPx` while `crosshair_hud` and the scene's
    ///   max-range elevation are set; others leave it nullopt.
    std::optional<float> crosshair_reach_drop_px;
    /// \brief Where the `crosshair` element centres this frame instead of its layout anchor, in
    ///   logical px (render::crosshairCentre); std::nullopt = the anchor. The 2D backend sets it
    ///   every frame to the mouse (window px / UiViewport::scale), the aim point of the slice
    ///   view; the 3D backend and `buildHudState` leave it unset. `crosshair_offset_y_px` still
    ///   applies on top, to the shapes only.
    std::optional<render::HudPoint> crosshair_anchor_override;
    /// \brief Gates the free-floating "Player Debug" ImGui window (`drawPlayerDebugPanel`) in both
    ///   backends' `drawFrame`. The game passes its F3 debug state (hidden until F3, toggled with
    ///   the force widget); `tools/scene_viewer` sets it from `--debug-panel`. Defaults to true.
    bool show_debug_panel = true;
    /// \brief This frame's overview (overview/overview.hpp), built by the render loop from the same
    ///   snapshot the rest of the HUD reads; nullptr = no minimap this frame. Non-owning, like
    ///   `layout`.
    OverviewFrame const* overview = nullptr;
    /// \brief The map's once-per-map height shading (world/overview_terrain.hpp); nullptr draws the
    ///   minimap without terrain. Non-owning.
    OverviewTerrain const* overview_terrain = nullptr;
    /// \brief The map's once-per-map visible structure footprints (overview/
    ///   overview_structures.hpp); nullptr draws none. Non-owning, like `overview_terrain`.
    OverviewStructures const* overview_structures = nullptr;
    /// \brief The map's play field (world/map_data.hpp's effectivePlayBounds), which the `minimap`
    ///   element frames in whole-map mode and outlines in both modes; nullopt = the overview's
    ///   map extent (render/minimap_layout.hpp's minimapField).
    std::optional<PlayBoundsMm> play_field;
    /// \brief Whether the world is on screen at all this frame (`sceneShowsWorldState`) -- the
    ///   world-view gate of the HUD element types `hudElementSceneGateOk` (render/hud.hpp) lists,
    ///   wider than `gameplay_hud`: a free-flying spectator has no body yet watches the world.
    ///   Filled by each backend's drawFrame like the other two.
    bool world_hud = false;
    /// \brief The local viewer's own facing this frame, radians in the sim's yaw convention (0 =>
    ///   world +x, increasing toward world +y -- render/camera3d.hpp's convention, the same one
    ///   `PlayerInputState::view_yaw` and `overview/overview.hpp`'s `OverviewAgent::
    ///   heading_milli_x/y` use), for the minimap's heading tick on the viewer's own row
    ///   (`OverviewAgent::is_viewer`). `nullopt` leaves that tick on the overview's own
    ///   replicated-yaw heading. Filled by each backend's `drawFrame` through
    ///   `minimapViewerHeadingYaw`: while the local ego itself is the viewer, the 3D backend's
    ///   mouselook yaw (`FrameScene::look_heading_yaw`) or the 2D backend's mouse-aim heading (the
    ///   yaw of the `weaponAim` frame the ego's held weapon already aims by); while following
    ///   another agent, that agent's replicated view yaw.
    std::optional<double> viewer_heading_yaw_override;
    /// \brief The local viewer's live horizontal field of view in degrees (this frame's FOV glide,
    ///   zoom included), for the minimap's FOV rays on the viewer's own row. Set by the 3D backend
    ///   only while the local ego itself is the viewer AND the camera is the ego's own
    ///   perspective view (not the side view, not the fly camera); `nullopt` otherwise and always
    ///   in the 2D backend -- the minimap then keeps its single heading tick.
    std::optional<double> viewer_fov_deg;
    /// \brief True while a modal window sits over the game (the settings menu, the loadout
    ///   screen, or the `k_connecting` box) -- set straight from `app::HudStateInput::modal_open`
    ///   by `buildHudState`, unlike `gameplay_hud`/`aim_hud`/`world_hud`, so it survives into each
    ///   backend's own local `HudState` copy unchanged.
    /// \detail Read through `hudOverlaysHidden`: each backend's `drawFrame` ANDs
    ///   `!hudOverlaysHidden(hud)` into `gameplay_hud`/`aim_hud`/`world_hud` before calling
    ///   `drawHudLayout` (a modal open hides every layout element gated by any of the three, the
    ///   same way a spectator's missing body already does) and gates its own world-space overlays
    ///   the layout does not cover (the 3D backend's nameplates and its `debug_vectors` force
    ///   widget/ground-normal line) on the same `!hudOverlaysHidden(hud)`, since those draw to the
    ///   ImGui foreground draw list and would otherwise paint straight through an opaque modal
    ///   window drawn earlier the same frame. False (the default) draws the HUD with no modal
    ///   handling.
    bool modal_open = false;
    /// \brief True for a picture with no HUD and no world overlay at all (the model shot): each
    ///   backend's `drawFrame` hides everything it hides for `modal_open` (`hudOverlaysHidden`),
    ///   without claiming a modal window is open. False (the default) leaves the overlays to the
    ///   other gates.
    bool overlays_hidden = false;
    /// \brief The unit speed readings display in (`GameConfig::speed_unit`); default km/h. Read
    ///   by `drawBarElement`'s `k_speed` case for both the inside number and the caption drawn
    ///   below the bar.
    render::SpeedUnit speed_unit = render::SpeedUnit::k_kmh;
    /// \brief True while the frame is a clamped-slice view: the 2D backend always; the 3D backend
    ///   in `ViewMode::k_side` unless a follow camera is active (`FrameScene::follow_active`),
    ///   which draws a 3D first- or third-person view. Filled by each backend's `drawFrame` like
    ///   `gameplay_hud`. Gates the `minimap` and `compass` elements off (`hudElementSceneGateOk`)
    ///   and resolves a `keymap` element's `set=auto` to the slice set.
    bool slice_view = false;
    /// \brief Per-stat visibility of `bar` elements, indexed by `HudBarStat`; all true by default.
    ///   A bar whose stat is false is skipped, and a grouped `panel` with no visible non-panel
    ///   member is skipped with it. From `HudStateInput::bar_stat_visible`.
    std::array<bool, 5> bar_stat_visible{true, true, true, true, true};
    /// \brief Count of the ego's own live placed items its arm pouch is tied to (mines for a mine
    ///   arm, marker turrets for a marker arm; `livePlacedCountForArm`) currently live in the world
    ///   (so the player knows a placed item is not being regenerated). The arm row's own pip bar
    ///   (hud.cpp's `draw_arm_row`) crosses out this many pips counting back from the loadout's
    ///   full carry capacity, past whatever `arm.items_ready` already fills -- 0 (the default)
    ///   draws every pip past `arm.items_ready` as an ordinary empty (still-refilling) pip. From
    ///   `HudStateInput::live_owned_placed`.
    std::uint8_t live_owned_placed = 0;
    /// \brief This frame's match view for the `score` element (drawScoreElement); nullptr or
    ///   `!show` draws nothing. Non-owning, like `layout`/`overview`.
    MatchHudView const* match = nullptr;
    /// \brief The team whose colours the HUD's frames wear: the followed agent's
    ///   `spawn.team_id` while the HUD follows one (`buildHudState`), else the local viewer's
    ///   own team (0 = MERC, `k_spectator_team` = spectating). Read by a `team_border=1` outline
    ///   and a `team_bg=1` background (looked up in the palette `drawHudLayout` is given), except
    ///   on a `player_list` and on a `voice_timers` whose own team is not 0.
    std::uint8_t local_team = 0;
    /// \brief This frame's flags (`FrameScene::flags`), for the `compass` element's flag ticks;
    ///   nullptr draws no flag ticks (and gates `compass` off entirely -- see hud.hpp). Non-owning.
    std::vector<FlagState> const* flags = nullptr;
    /// \brief The horizontal field of view the `compass` element spans, in degrees
    ///   (`GameConfig::fov_deg`).
    double fov_deg = 90.0;
    /// \brief Yaw the `compass` element is centred on: `yawFromQuantum(snapshot.view_yaw)` when
    ///   `has_player_state`, else `nullopt` (a free-flying spectator has no facing to centre on).
    ///   Set only by `app::buildHudState`, never by a backend.
    std::optional<double> compass_yaw_rad;
    /// \brief This frame's `announce` feed lines, newest first, already aged to an `alpha > 0` --
    ///   an empty vector draws nothing.
    std::vector<HudAnnouncement> announcements;
    /// \brief This frame's `eventlog` feed lines (kills, knock-outs, flag grabs/returns/captures,
    ///   connects, disconnects, team joins -- ui/event_log.hpp), oldest first and newest last,
    ///   already aged to an `alpha > 0`. An empty vector draws nothing.
    std::vector<HudAnnouncement> event_log;
    /// \brief The spectator HUD's player-list rows (ui::buildSpectatorRows); nullptr = every
    ///   `player_list` element draws nothing and is never hit. Non-owning, like `layout`.
    std::vector<render::SpectatorRow> const* spectator_rows = nullptr;
    /// \brief The replay's playback state; nullptr or `!active` = `timeline`, `transport` and
    ///   `speed_dial` draw nothing and are never hit. Non-owning, like `layout`.
    PlaybackView const* playback = nullptr;
    /// \brief The followed player's name announcement to draw this frame (drawHudLayout draws it
    ///   last, on top of every element, whenever set with `alpha > 0`), or empty.
    std::optional<FollowAnnouncementView> follow_announcement;
    /// \brief The K/M death prompt to draw this frame (drawHudLayout draws it last but one, before
    ///   the follow announcement, whatever the layout, when set and `visible`), or empty.
    std::optional<DeathPromptView> death_prompt;
    /// \brief This frame's spot callouts in chat order, oldest first (shell::spotPingsFrom); may
    ///   hold pings past render::k_spot_ping_duration_ns -- the minimap draws only active ones.
    ///   Left empty by buildHudState; the app fills it once the frame's scene exists.
    std::vector<HudSpotPing> spot_pings;
    /// \brief This frame's offense voice-timer rows of the followed player's team while one is
    ///   followed, else of all teams (shell::voiceTimerRows with that team or without one), soonest
    ///   end first; read by a `voice_timers` element whose team is 0; empty: the box draws nothing.
    ///   Filled by the app.
    std::vector<HudVoiceTimer> offense_timers;
    /// \brief As offense_timers, for the defense box.
    std::vector<HudVoiceTimer> defense_timers;
    /// \brief This frame's offense voice-timer rows per team: index t - 1 holds team t's rows
    ///   (shell::voiceTimerRows with that team), soonest end first; read by a `voice_timers`
    ///   element whose team is t. Filled by the app; empty draws nothing.
    std::array<std::vector<HudVoiceTimer>, render::k_hud_max_team> team_offense_timers;
    /// \brief As team_offense_timers, for the defense box.
    std::array<std::vector<HudVoiceTimer>, render::k_hud_max_team> team_defense_timers;
};

/// \brief Whether `hud` hides the gameplay HUD and every world-space overlay (nameplates, health
///   bars, knowledge and flag markers, debug vectors, the attach indicator): `hud.modal_open ||
///   hud.overlays_hidden`. Both backends gate on this instead of reading either flag alone.
[[nodiscard]] inline bool hudOverlaysHidden(HudState const& hud) {
    return hud.modal_open || hud.overlays_hidden;
}

// One already-joined scoreboard row: the agent's display name (roster name, or
// a locally-derived bot name) plus its authoritative stats. The render loop
// joins the roster/bots against the server stats into these, so the scoreboard
// draw stays a plain table with no roster/session lookup of its own.
struct ScoreRow {
    std::string name;
    // Which team the row belongs to (0 = MERC) -- the scoreboard groups on
    // it and totals each group. Server-owned, so it holds while the player is
    // dead and has no body.
    std::uint8_t team_id = 0;
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int64_t top_speed_mm_s = 0;
    std::int64_t captures = 0;
    std::int64_t returns = 0;
    // The mode's own SCORE column (GameServer::scoreboardScore), computed authoritatively
    // server-side (or by the local session) -- never recomputed here.
    std::int64_t score = 0;
    // PlayerScore::present (default true): false draws this row grey, below the present rows of
    // its team block and above the total (ui::scoreRowBefore/layoutScoreboard).
    bool present = true;
    // The 1-based place of this player in its team's shootout line as announced
    // (MatchViewState::shootout_lines; ui/shootout_line.hpp shootoutLinePosition): 1 is the
    // front. 0 = not in the shown line (eliminated, waiting for the next round, warmup, every
    // other mode).
    std::int64_t line_position = 0;
    /// \brief The row's role in a mode with roles (modeHasRoles), nullopt in every other mode;
    ///   set by ui::scoreRowsFrom.
    std::optional<PlayerRole> role;
    /// \brief The other counts of the match-end table (PlayerScore::counts).
    MatchCounts counts;
};

}  // namespace unbound
