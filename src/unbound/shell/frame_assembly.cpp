/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/frame_assembly.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/rules/spawn_marker_visibility.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/zone_flag_mode.hpp"
#include "src/unbound/shell/follow_layout.hpp"
#include "src/unbound/shell/frame_pacing.hpp"
#include "src/unbound/shell/funnel.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/replay_label.hpp"
#include "src/unbound/shell/watcher_filter.hpp"
#include "src/unbound/ui/follow_announcement.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/ui/spectate.hpp"
#include "src/unbound/ui/spectator_rows.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/knowledge.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_fps_window_ns = 1'000'000'000;

[[nodiscard]] RenderColor rgbColor(int r, int g, int b) {
    return RenderColor{static_cast<float>(r) / 255.0F, static_cast<float>(g) / 255.0F,
                       static_cast<float>(b) / 255.0F, 1.0F};
}

[[nodiscard]] AgentIdentity const* findTag(std::vector<AgentIdentity> const& roster,
                                           std::uint64_t agent_id) {
    for (AgentIdentity const& tag : roster) {
        if (tag.agent_id == agent_id) return &tag;
    }
    return nullptr;
}

void issuePlayback(RequestState& ids, ShellRequests& requests, PlaybackCommandKind kind,
                   std::int64_t command_ns) {
    issue(ids, requests, PlaybackCommand{0, kind, command_ns});
}

void issueSpeed(RequestState& ids, ShellRequests& requests, int percent) {
    PlaybackCommand command{0, PlaybackCommandKind::k_set_speed, 0};
    command.percent = percent;
    issue(ids, requests, command);
}

[[nodiscard]] std::vector<SpawnMarker> spawnMarkersOf(FrameInputs const& in,
                                                      AssemblyContext const& context,
                                                      FunnelState const& funnel, bool playing) {
    SessionView const& view = *in.view;
    GameConfig const& config = *in.config;
    std::vector<SpawnMarker> markers;
    for (SpawnMarkerTag const& m : *view.spawn_markers) {
        if (!spawnMarkerVisibleTo(m.team_id, pickingTeam(funnel))) continue;
        SpawnMarker marker;
        marker.origin = m.origin;
        marker.direction = m.direction;
        if (AgentIdentity const* tag = findTag(*view.roster, m.agent_id); tag != nullptr) {
            marker.fill = rgbColor(tag->body_color.r, tag->body_color.g, tag->body_color.b);
            marker.ring = rgbColor(tag->effect_color.r, tag->effect_color.g, tag->effect_color.b);
            marker.name = tag->name;
        } else {
            marker.fill = rgbColor(160, 160, 160);
            marker.ring = rgbColor(230, 230, 230);
            marker.name = "player";
        }
        if (sameSide(m.team_id, pickingTeam(funnel))) {
            marker.exclusion_radius_mm = context.reservation_distance_mm;
        }
        markers.push_back(std::move(marker));
    }
    if ((in.session->net_mode == ShellNetMode::k_local || !view.local.agent_id) && !playing &&
        funnel.remembered_spawn) {
        SpawnMarker marker;
        marker.origin = funnel.remembered_spawn->origin;
        marker.direction = funnel.remembered_spawn->direction;
        marker.fill = rgbColor(config.player_color_r, config.player_color_g, config.player_color_b);
        marker.ring = rgbColor(config.effect_color_r, config.effect_color_g, config.effect_color_b);
        marker.name = config.player_name;
        markers.push_back(std::move(marker));
    }
    return markers;
}

/// \brief Disables every enabled `player_list` element of `layout` whose `team` is a numbered team
///   (1..k_hud_max_team) other than `team`.
void disableOtherTeamLists(render::HudLayout& layout, std::uint8_t team) {
    for (render::HudElement& element : layout.elements) {
        if (element.type == render::HudElementType::k_player_list && element.team >= 1 &&
            element.team <= render::k_hud_max_team && element.team != team) {
            element.enabled = false;
        }
    }
}

/// \brief Rebuilds `state.drawn_layout` from the active layout, `state.followed_team` and
///   `watcher_team` when the stored key differs from this frame's, and stores the key.
/// \detail `watcher_team` is the numbered team of this frame's team watcher, or nullopt; with it
///   the other numbered teams' player lists are disabled in the resolved layout.
void refreshDrawnLayout(AssemblyState& state, HotReloadState const& reload,
                        std::optional<std::uint8_t> watcher_team) {
    render::HudLayout const& source = activeHudLayout(state, reload);
    HudLayoutOrigin const origin{&source, reload.layouts_generation};
    bool const current = state.drawn_built && state.drawn_origin == origin &&
                         state.drawn_team == state.followed_team &&
                         state.drawn_watcher_team == watcher_team;
    if (current) return;
    state.drawn_layout = resolveFollowLayout(source, state.followed_team);
    if (watcher_team.has_value()) disableOtherTeamLists(state.drawn_layout, *watcher_team);
    state.drawn_origin = origin;
    state.drawn_team = state.followed_team;
    state.drawn_watcher_team = watcher_team;
    state.drawn_built = true;
}

}  // namespace

AssemblyState makeAssemblyState(std::int64_t now_ns) {
    AssemblyState state;
    state.fps_window_start_ns = now_ns;
    return state;
}

void beginAssemblyFrame(AssemblyState& state, SessionView const& view, ShellSession const& session,
                        DeathState const& death, bool debug_spectate, std::int64_t now_ns) {
    for (PlayerState const& b : *view.others) {
        state.bot_suit_memory[b.spawn.agent_id] = b.spawn.suit_type;
    }
    std::int64_t const snapshot_ns = toNanos(view.local.world_tick);
    if (snapshot_ns != state.last_snapshot_ns) {
        state.snapshot_arrival_ns = now_ns;
        state.last_snapshot_ns = snapshot_ns;
    }
    ++state.frame_count;
    std::int64_t const elapsed_ns = now_ns - state.fps_window_start_ns;
    if (elapsed_ns >= k_fps_window_ns) {
        state.fps = state.frame_count / (static_cast<double>(elapsed_ns) / 1e9);
        state.frame_count = 0;
        state.fps_window_start_ns = now_ns;
    }
    state.spectator_hud_active =
        ui::usesSpectatorCameras(view.local.has_body, view.local.bodiless_kind) ||
        session.replay_mode || death.killcam_on || death.death_cam_posed || view.highlight.active ||
        debug_spectate;
    if (!state.spectator_hud_active) state.hud_hidden = false;
    state.teamless = view.team_count == 0;
}

render::HudLayout const& spectatorHudLayout(AssemblyState const& state,
                                            HotReloadState const& reload) {
    return state.teamless ? reload.teamless_spectator_hud_layout : reload.spectator_hud_layout;
}

render::HudLayout const& activeHudLayout(AssemblyState const& state, HotReloadState const& reload) {
    static render::HudLayout const k_empty_layout;
    if (state.hud_hidden && state.spectator_hud_active) return k_empty_layout;
    return state.spectator_hud_active && !state.follow_hud_active
               ? spectatorHudLayout(state, reload)
               : reload.hud_layout;
}

render::HudLayout const& drawnHudLayout(AssemblyState const& state) { return state.drawn_layout; }

HudPointerOutput updateHudPointer(AssemblyState& state, FrameInputs const& in,
                                  HudPointerInputs const& pointer, RequestState& ids,
                                  ShellRequests& requests) {
    HudPointerOutput out;
    SessionView const& view = *in.view;
    render::HudLayout const& layout = drawnHudLayout(state);
    HudState hit_state;
    hit_state.spectator_rows = state.spectator_hud_active ? &state.spectator_rows : nullptr;
    hit_state.playback = view.replay_playback.active ? &view.replay_playback : nullptr;
    int const hud_w = std::max(1, static_cast<int>(in.display_width));
    int const hud_h = std::max(1, static_cast<int>(in.display_height));
    if (pointer.press.has_value() && state.spectator_hud_active) {
        std::optional<render::SpectatorHudAction> const action = render::spectatorHudHit(
            layout, hit_state, hud_w, hud_h, pointer.press->first / in.ui_scale,
            pointer.press->second / in.ui_scale);
        if (action.has_value()) {
            out.hit = true;
            switch (action->kind) {
                case render::SpectatorHudActionKind::k_follow:
                    out.follow_agent = action->agent_id;
                    break;
                case render::SpectatorHudActionKind::k_seek:
                    issuePlayback(ids, requests, PlaybackCommandKind::k_jump_to, action->ns);
                    state.scrub_timeline_index = action->element_index;
                    state.scrub_last_ns = action->ns;
                    state.scrub_timeline_origin = state.drawn_origin;
                    break;
                case render::SpectatorHudActionKind::k_jump_by:
                    issuePlayback(ids, requests, PlaybackCommandKind::k_jump_by, action->ns);
                    break;
                case render::SpectatorHudActionKind::k_toggle_pause:
                    issuePlayback(ids, requests, PlaybackCommandKind::k_toggle_pause, 0);
                    break;
                case render::SpectatorHudActionKind::k_faster:
                    issuePlayback(ids, requests, PlaybackCommandKind::k_faster, 0);
                    break;
                case render::SpectatorHudActionKind::k_slower:
                    issuePlayback(ids, requests, PlaybackCommandKind::k_slower, 0);
                    break;
                case render::SpectatorHudActionKind::k_reset_speed:
                    issuePlayback(ids, requests, PlaybackCommandKind::k_reset, 0);
                    break;
                case render::SpectatorHudActionKind::k_set_speed: {
                    int const percent = playbackPercentAtFraction(action->fraction);
                    issueSpeed(ids, requests, percent);
                    state.scrub_speed_index = action->element_index;
                    state.scrub_last_percent = percent;
                    state.scrub_speed_origin = state.drawn_origin;
                    break;
                }
            }
        }
    }
    if (state.scrub_timeline_index.has_value() && !pointer.press.has_value()) {
        bool const scrub_valid = state.scrub_timeline_origin == state.drawn_origin &&
                                 state.spectator_hud_active && hit_state.playback != nullptr &&
                                 *state.scrub_timeline_index < layout.elements.size();
        if (scrub_valid) {
            std::int64_t const seek_ns = render::timelineSeekNs(
                layout.elements[*state.scrub_timeline_index], *hit_state.playback, hud_w, hud_h,
                pointer.mouse_x / in.ui_scale);
            if (seek_ns != state.scrub_last_ns) {
                state.scrub_last_ns = seek_ns;
                issuePlayback(ids, requests, PlaybackCommandKind::k_jump_to, seek_ns);
            }
        } else {
            state.scrub_timeline_index.reset();
        }
    }
    if (state.scrub_speed_index.has_value() && !pointer.press.has_value()) {
        bool const drag_valid = state.scrub_speed_origin == state.drawn_origin &&
                                state.spectator_hud_active && hit_state.playback != nullptr &&
                                *state.scrub_speed_index < layout.elements.size();
        if (drag_valid) {
            int const percent = playbackPercentAtFraction(
                render::speedBarFraction(layout.elements[*state.scrub_speed_index], hud_w, hud_h,
                                         pointer.mouse_x / in.ui_scale));
            if (percent != state.scrub_last_percent) {
                state.scrub_last_percent = percent;
                issueSpeed(ids, requests, percent);
            }
        } else {
            state.scrub_speed_index.reset();
        }
    }
    return out;
}

void endHudDrags(AssemblyState& state) {
    state.scrub_timeline_index.reset();
    state.scrub_speed_index.reset();
}

double advanceSubTick(AssemblyState& state, std::int64_t snapshot_ns, std::int64_t now_ns,
                      std::int64_t tick_wall_ns) {
    double frac = subTickFraction(now_ns, state.snapshot_arrival_ns, tick_wall_ns);
    if (snapshot_ns == state.sub_tick_frac_snapshot_ns) {
        frac = std::max(frac, state.last_sub_tick_frac);
    }
    state.sub_tick_frac_snapshot_ns = snapshot_ns;
    state.last_sub_tick_frac = frac;
    return frac;
}

std::string displayName(AssemblyState const& state, std::vector<AgentIdentity> const& roster,
                        std::vector<PlayerState> const& bots, std::uint64_t id) {
    if (AgentIdentity const* tag = findTag(roster, id); tag != nullptr) return tag->name;
    for (PlayerState const& b : bots) {
        if (b.spawn.agent_id == id) return std::string(botDisplayName(b.spawn.suit_type));
    }
    if (auto const it = state.bot_suit_memory.find(id); it != state.bot_suit_memory.end()) {
        return std::string(botDisplayName(it->second));
    }
    return "agent " + std::to_string(id);
}

ReplayLabelView replayLabelFor(AssemblyState& state, replay::Status const& status,
                               std::int64_t now_ns) {
    if (status.session != state.seen_replay_session) {
        state.seen_replay_session = status.session;
        state.seen_replay_saves = 0;
    }
    if (status.saves != state.seen_replay_saves) {
        state.seen_replay_saves = status.saves;
        state.replay_saved_until_ns = now_ns + (k_saved_label_ms * 1'000'000);
    }
    ReplayLabelView label;
    label.saved = status.saves > 0 && now_ns < state.replay_saved_until_ns;
    label.text = app::replayLabel(status, label.saved);
    return label;
}

FrameAssembly assembleFrame(AssemblyState& state, FrameInputs const& in,
                            AssemblyContext const& context, ScreenState const& screen,
                            CameraState const& cameras, DeathState const& death,
                            FunnelState const& funnel, HotReloadState const& reload) {
    SessionView const& view = *in.view;
    GameConfig const& config = *in.config;
    GameMap const& map = context.map;
    PlayerState const& snapshot = view.local.state;
    std::vector<PlayerState> const& bots = *view.others;
    std::vector<AgentIdentity> const& roster = *view.roster;
    std::vector<FlagState> const& flags = *view.flags;
    std::int64_t const now_ns = in.now_ns;
    std::int64_t const snapshot_ns = toNanos(view.local.world_tick);
    bool const playing = screen.app_mode == AppMode::k_playing;
    bool const connecting = screen.app_mode == AppMode::k_connecting;

    FrameAssembly out;
    refillSpectatorTargets(cameras, view, &state.spectator_targets);
    PlayerState const* const followed =
        spectatorCamerasOn(cameras) ? ui::followedAgent(state.spectator_targets, cameras.spectate)
                                    : nullptr;
    state.follow_hud_active = state.spectator_hud_active && cameras.spectating &&
                              !cameras.debug_spectate && followed != nullptr &&
                              context.spectator_frame.has_value() &&
                              context.spectator_frame->follow_id == followed->spawn.agent_id &&
                              context.spectator_frame->view != ui::FollowView::k_freelook;
    bool const replayed_player_hud =
        state.follow_hud_active && (death.killcam_on || view.highlight.active);
    state.followed_team = followed != nullptr && !replayed_player_hud
                              ? std::optional<std::uint8_t>(followed->spawn.team_id)
                              : std::nullopt;
    bool const on_spawn_map = screen.app_mode == AppMode::k_birds_eye_select_spawn &&
                              (!view.local.has_body || spawnHeld(view.local));
    bool const watcher = !cameras.debug_spectate && in.knowledge != nullptr &&
                         in.round_knowledge != nullptr &&
                         (state.spectator_hud_active || death.death_cam_posed || on_spawn_map);
    out.watcher = watcher;
    std::optional<std::uint8_t> watcher_team;
    if (watcher && in.knowledge->side.team_id >= 1 && in.knowledge->side.team_id <= k_max_teams) {
        watcher_team = in.knowledge->side.team_id;
    }
    refreshDrawnLayout(state, reload, watcher_team);
    bool const hud_hidden = state.hud_hidden && state.spectator_hud_active;
    out.hud_hidden = hud_hidden;
    bool const spectator_rows_shown = state.spectator_hud_active && !hud_hidden;
    bool const ego_in_world = view.local.has_body && !death.killcam_on && !view.highlight.active;
    out.ego_in_world = ego_in_world;

    app::ShellHudInputs& hud = out.hud;
    hud.spectating = cameras.spectating;
    hud.show_debug_panel = cameras.debug_overlay_visible;
    hud.followed = followed;
    hud.app_mode = screen.app_mode;
    hud.pending_suit_type = funnel.pending_loadout.suit;
    hud.fps = state.fps;
    hud.max_fps = fpsReference(config.vsync, config.max_render_fps, in.display_refresh_hz);
    hud.layout = &state.drawn_layout;
    hud.spectator_layout = spectator_rows_shown && !state.follow_hud_active;
    if (spectator_rows_shown) {
        std::vector<PlayerState> row_agents;
        if (ego_in_world) row_agents.push_back(snapshot);
        row_agents.insert(row_agents.end(), bots.begin(), bots.end());
        state.spectator_rows = ui::buildSpectatorRows(
            row_agents, roster, *view.stats, flags,
            followed != nullptr ? std::optional<std::uint64_t>(followed->spawn.agent_id)
                                : std::nullopt,
            state.spectator_rows);
        if (watcher_team.has_value()) {
            std::erase_if(state.spectator_rows, [&](render::SpectatorRow const& row) {
                return row.team != *watcher_team;
            });
        } else if (watcher && in.knowledge->side.team_id == 0) {
            std::erase_if(state.spectator_rows, [&](render::SpectatorRow const& row) {
                return row.agent_id != in.knowledge->side.agent_id &&
                       std::ranges::none_of(state.spectator_targets, [&](PlayerState const& agent) {
                           return agent.spawn.agent_id == row.agent_id;
                       });
            });
        }
        hud.spectator_rows = &state.spectator_rows;
    } else {
        state.spectator_rows.clear();
    }
    hud.crosshair = &reload.crosshair_set;
    hud.keys = app::hudKeyLevelsFromActionLevels(context.levels);
    hud.weapon_keys = context.weapon_keys;
    hud.key_labels = context.key_labels;
    hud.modal_open = context.modal_open;
    hud.speed_unit =
        render::speedUnitFromToken(config.speed_unit).value_or(render::SpeedUnit::k_kmh);
    hud.bar_stat_visible = context.tutorial != nullptr
                               ? std::array<bool, 5>{context.tutorial->show_health_bars,
                                                     context.tutorial->show_health_bars,
                                                     context.tutorial->show_energy_bar, true, true}
                               : std::array<bool, 5>{true, true, true, true, true};

    app::FrameSceneInput& scene = out.scene;
    scene.bots = bots;
    scene.projectiles = *view.projectiles;
    scene.explosions = *view.explosions;
    scene.deployables = *view.deployables;
    scene.ended_rounds = *view.ended_rounds;
    if (watcher) {
        WatcherWithheld withheld =
            withheldFromWatcher(*in.knowledge, *in.round_knowledge, scene.bots, scene.deployables);
        scene.withheld_agents = std::move(withheld.agents);
        scene.withheld_deployables = std::move(withheld.deployables);
        filterSceneForWatcher(*in.knowledge, *in.round_knowledge, &scene.bots, &scene.projectiles,
                              &scene.ended_rounds, &scene.deployables, &scene.explosions);
    }

    state.overview_agents.clear();
    if (ego_in_world) state.overview_agents.push_back(snapshot);
    state.overview_agents.insert(state.overview_agents.end(), scene.bots.begin(), scene.bots.end());
    std::optional<std::uint64_t> const overview_viewer_agent_id =
        followed != nullptr
            ? std::optional<std::uint64_t>(followed->spawn.agent_id)
            : (ego_in_world ? std::optional<std::uint64_t>(snapshot.spawn.agent_id) : std::nullopt);
    state.overview_frame = buildOverviewFrame(
        OverviewSource{state.overview_agents, scene.projectiles, scene.explosions, flags,
                       tickFromNanos(snapshot_ns), overview_viewer_agent_id, in.knowledge,
                       scene.ended_rounds},
        map);
    if (context.tutorial != nullptr && !context.tutorial->show_flags) {
        state.overview_frame.flags.clear();
    }
    hud.overview = &state.overview_frame;
    PlayerState const* const minimap_viewer =
        followed != nullptr ? followed : (ego_in_world ? &snapshot : nullptr);
    std::uint32_t minimap_level = context.overview_levels.default_level;
    if (minimap_viewer != nullptr) {
        std::uint64_t const viewer_id = minimap_viewer->spawn.agent_id;
        std::optional<std::uint32_t> const held =
            state.minimap_level_agent == viewer_id ? state.minimap_level : std::nullopt;
        auto const& feet = minimap_viewer->live.body.position;
        minimap_level =
            overviewLevelAt(map, context.overview_levels.layers,
                            milliMetersF64(static_cast<double>(toMillimeters(feet.x))),
                            milliMetersF64(static_cast<double>(toMillimeters(feet.y))),
                            milliMetersF64(static_cast<double>(toMillimeters(feet.z))), held);
        state.minimap_level = minimap_level;
        state.minimap_level_agent = viewer_id;
    } else {
        state.minimap_level.reset();
        state.minimap_level_agent.reset();
    }
    hud.overview_terrain = &context.overview_levels.at(minimap_level);
    hud.play_field = effectivePlayBounds(map);
    hud.overview_structures = &context.overview_structures.at(minimap_level);
    hud.match = context.match;
    hud.fov_deg = static_cast<double>(config.fov_deg);
    hud.announcements = context.announcements;
    hud.event_log = context.event_log;
    if (cameras.follow_announcement.has_value() && !hud_hidden && !context.modal_open) {
        float const alpha =
            ui::followAnnouncementAlpha(now_ns - cameras.follow_announcement->started_ns);
        if (alpha > 0.0F) {
            hud.follow_announcement = FollowAnnouncementView{
                displayName(state, roster, bots, cameras.follow_announcement->agent_id), alpha};
        }
    }

    scene.now_ns = now_ns;
    scene.snapshot_ns = snapshot_ns;
    scene.snapshot_arrival_ns = state.snapshot_arrival_ns;
    scene.slice = context.slice;
    scene.aim_clamp = in.view->constraint.plane;
    scene.app_mode = screen.app_mode;
    scene.view_mode = cameras.view_mode;
    scene.fly_active = false;
    scene.debug_overlay = cameras.debug_overlay_visible;
    scene.look_heading_yaw = cameras.look_heading_yaw;
    scene.look_view_pitch = cameras.look_view_pitch;
    scene.fov_target_deg = context.fov_target_deg;
    scene.fov_transition_ms = static_cast<double>(config.fov_transition_ms);
    scene.tick_wall_ns = context.tick_wall_ns;
    scene.agent_frac = context.sub_tick_frac;
    scene.pose_frac = scene.agent_frac;
    scene.follow_active = followed != nullptr;
    scene.follow_first_person = cameras.spectator_camera.followView() == ui::FollowView::k_first;
    if (followed != nullptr) {
        if (!scene.follow_first_person) {
            scene.third_person_rig = thirdPortRig(config, cameras.spectate_port);
        }
    } else if (cameras.view_mode == ViewMode::k_third) {
        scene.third_person_rig = thirdPortRig(config, cameras.mouselook_view);
    }
    if (context.spectator_frame.has_value()) {
        scene.look_heading_yaw = context.spectator_frame->look_yaw_rad;
        scene.look_view_pitch = context.spectator_frame->look_pitch_rad;
        scene.camera_override = context.spectator_frame->camera_override;
        scene.fly_active = context.spectator_frame->camera_override.has_value();
    }
    if (context.death_cam_pose.has_value() && !death.killcam_on) {
        scene.camera_override = context.death_cam_pose;
        scene.fly_active = true;
    }
    scene.follow_state = followed != nullptr ? *followed : PlayerState{};
    scene.ego_has_body = ego_in_world;
    scene.ego = snapshot;
    scene.ego_player =
        Color{static_cast<U8>(config.player_color_r), static_cast<U8>(config.player_color_g),
              static_cast<U8>(config.player_color_b), 255};
    scene.ego_effect =
        Color{static_cast<U8>(config.effect_color_r), static_cast<U8>(config.effect_color_g),
              static_cast<U8>(config.effect_color_b), 255};
    scene.ego_name = config.player_name;
    scene.ego_gender = genderFromName(config.player_gender).value_or(Gender::k_male);
    scene.roster = roster;
    scene.knowledge = in.knowledge;
    if (cameras.debug_spectate && ego_in_world) {
        scene.ego_has_body = false;
        scene.view_mode = ViewMode::k_third;
        scene.bots.push_back(snapshot);
        AgentIdentity tag;
        tag.agent_id = snapshot.spawn.agent_id;
        tag.name = config.player_name;
        tag.body_color = scene.ego_player;
        tag.effect_color = scene.ego_effect;
        tag.gender = scene.ego_gender;
        scene.roster.insert(scene.roster.begin(), tag);
    }
    scene.rubber_patches = *view.rubber_patches;
    scene.flags = flags;
    scene.presentation = *view.presentation;
    scene.agent_debug = *view.agent_debug;
    scene.round_epoch = view.round_epoch;
    scene.flag_stands = context.flag_stands;
    scene.mouse_x = context.mouse_x;
    scene.mouse_y = context.mouse_y;

    SceneOverlays& overlays = out.overlays;
    overlays.ego_attach_face = ego_in_world ? context.ego_lock_face : std::nullopt;
    overlays.suit_model =
        render::suitModelFromToken(config.suit_model).value_or(render::SuitModel::k_body);
    overlays.self_view =
        render::selfViewFromToken(config.self_view).value_or(render::SelfView::k_med);
    overlays.body_motion = config.body_motion;
    overlays.death_debris = config.death_debris;
    overlays.glow_percent = config.glow_percent;
    overlays.local_lights = config.local_lights;
    overlays.bounds_grid_distance_m = config.bounds_grid_distance_m;
    overlays.first_person_tilt_percent = config.first_person_tilt_percent;
    overlays.have_live_pick = funnel.have_live_pick;
    overlays.live_pick_point = funnel.pending_spawn_point;
    overlays.show_spawn_zones = !playing && !connecting && !map.spawn_zones.empty();
    overlays.spawn_zone_team = pickingTeam(funnel);
    overlays.spawn_zone_own_dimmed =
        funnel.spawn_exit_refused_at_ns.has_value() &&
        !ui::spawnZoneBlinkOn(now_ns - *funnel.spawn_exit_refused_at_ns);
    if (overlays.show_spawn_zones && funnel.spawn_veil_at_ns.has_value()) {
        overlays.spawn_zone_veil =
            ui::spawnVeilAlpha(now_ns - *funnel.spawn_veil_at_ns) * ui::k_spawn_veil_max_alpha;
    }
    ui::FunnelPanels const panels = funnelPanelsOf(funnel, *in.session);
    if (overlays.show_spawn_zones) {
        if (panels.team == ui::PanelState::k_active) {
            overlays.spawn_zone_team = funnel.hovered_team.value_or(pickingTeam(funnel));
            overlays.spawn_zone_own_dimmed = !funnel.hovered_team.has_value();
        } else if (!panels.map_active) {
            overlays.spawn_zone_own_dimmed = true;
        }
        if (!panels.map_active) overlays.spawn_zone_veil = ui::k_map_inactive_veil_alpha;
    }
    std::span<std::uint8_t const> const zone_owners = zoneOwnersForMap(view, map);
    bool const hides_neutral_zones = view.match.mode_announced &&
                                     !modePlaysZoneFlags(view.match.mode) &&
                                     isNumberedTeam(overlays.spawn_zone_team);
    overlays.spawn_zone_effective_teams.reserve(map.spawn_zones.size());
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        std::uint8_t const team = effectiveSpawnZoneTeam(map, zone_owners, i);
        overlays.spawn_zone_effective_teams.push_back(
            hides_neutral_zones && team == k_zone_neutral ? k_zone_closed : team);
    }
    overlays.spawn_markers = spawnMarkersOf(in, context, funnel, playing);
    if (context.tutorial != nullptr && context.tutorial->marker.has_value()) {
        ui::TutorialView const& tutorial = *context.tutorial;
        CourseMarker marker;
        marker.center_mm = Vec3d{tutorial.marker->center_x_mm, tutorial.marker->center_y_mm,
                                 tutorial.marker->center_z_mm};
        marker.half_extents_mm = Vec3d{tutorial.marker->half_x_mm, tutorial.marker->half_y_mm,
                                       tutorial.marker->half_z_mm};
        marker.color = k_course_target_color;
        overlays.course_markers.push_back(marker);
    }
    if (context.tutorial != nullptr) {
        for (std::size_t const done : context.tutorial->done_signs) {
            overlays.sign_tints.push_back(SignTint{done, k_course_done_sign_color, false});
        }
    }
    if (context.tutorial != nullptr && context.tutorial->lit_sign.has_value()) {
        overlays.sign_tints.push_back(
            SignTint{*context.tutorial->lit_sign, k_course_target_color, true});
    }
    if (context.tutorial != nullptr) {
        for (ui::TutorialProp const& prop : context.tutorial->props) {
            CourseProp out_prop;
            out_prop.center_mm = Vec3d{prop.center_x_mm, prop.center_y_mm, prop.center_z_mm};
            if (prop.is_suit) {
                out_prop.suit = static_cast<suit::SuitType>(prop.suit);
            } else {
                out_prop.weapon = static_cast<weapon::WeaponType>(prop.weapon);
            }
            out_prop.outline_half_x_mm = prop.half_x_mm;
            out_prop.outline_half_y_mm = prop.half_y_mm;
            out_prop.floor_z_mm = prop.floor_z_mm;
            overlays.course_props.push_back(out_prop);
        }
        for (ui::TutorialGlow const& glow : context.tutorial->glows) {
            CourseGlow out_glow;
            out_glow.center_mm = Vec3d{glow.center_x_mm, glow.center_y_mm, glow.center_z_mm};
            out_glow.radius_mm = glow.radius_mm;
            out_glow.color = RenderColor{glow.red, glow.green, glow.blue, 1.0F};
            overlays.course_glows.push_back(out_glow);
        }
        overlays.show_flag_markers = context.tutorial->show_flags;
    }
    bool const tab_shows_board = k_key_tab < in.held_keys.size() && in.held_keys[k_key_tab] &&
                                 !context.tab_spent && !context.chat_input_open;
    overlays.show_scoreboard =
        !context.large_scoreboard_open && (tab_shows_board || context.track_scoreboard);
    bool const lists_spectators = overlays.show_scoreboard || context.large_scoreboard_open;
    bool const scoreboard_in_column =
        screen.app_mode == AppMode::k_birds_eye_select_spawn && panels.scoreboard_over_lower;
    if (lists_spectators || scoreboard_in_column) {
        overlays.scoreboard = ui::scoreRowsFrom(*view.stats, roster, bots, state.bot_suit_memory,
                                                view.match.shootout_lines, view.match.mode);
        if (context.tutorial != nullptr && !context.tutorial->show_teams) {
            for (auto& row : overlays.scoreboard) row.team_id = 0;
        }
    }
    if (lists_spectators) overlays.spectators = *view.spectators;
    overlays.scoreboard_clickable = !context.relative_mouse && !context.body_takes_fire;
    overlays.match = context.match != nullptr ? *context.match : MatchHudView{};
    return out;
}

FrameScene buildAssembledScene(FrameAssembly const& assembly, ColorPalette const& palette) {
    FrameScene scene = app::buildFrameScene(assembly.scene, palette);
    SceneOverlays const& overlays = assembly.overlays;
    scene.ego_attach_face = overlays.ego_attach_face;
    scene.suit_model = overlays.suit_model;
    scene.self_view = overlays.self_view;
    scene.body_motion = overlays.body_motion;
    scene.death_debris = overlays.death_debris;
    scene.glow_percent = overlays.glow_percent;
    scene.local_lights = overlays.local_lights;
    scene.bounds_grid_distance_m = overlays.bounds_grid_distance_m;
    scene.first_person_tilt_percent = overlays.first_person_tilt_percent;
    scene.have_live_pick = overlays.have_live_pick;
    scene.live_pick_point = overlays.live_pick_point;
    scene.show_spawn_zones = overlays.show_spawn_zones;
    scene.spawn_zone_team = overlays.spawn_zone_team;
    scene.spawn_zone_own_dimmed = overlays.spawn_zone_own_dimmed;
    scene.spawn_zone_veil = overlays.spawn_zone_veil;
    scene.spawn_zone_effective_teams = overlays.spawn_zone_effective_teams;
    scene.spawn_markers = overlays.spawn_markers;
    scene.course_markers = overlays.course_markers;
    scene.course_props = overlays.course_props;
    scene.course_glows = overlays.course_glows;
    scene.sign_tints = overlays.sign_tints;
    scene.show_flag_markers = overlays.show_flag_markers;
    scene.show_scoreboard = overlays.show_scoreboard;
    scene.scoreboard = overlays.scoreboard;
    scene.spectators = overlays.spectators;
    scene.scoreboard_clickable = overlays.scoreboard_clickable;
    scene.match = overlays.match;
    return scene;
}

}  // namespace unbound::shell
