/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/funnel.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <variant>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/shell/loadout_notice.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/spawn_marker.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/mode_change.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/suit_cap.hpp"

namespace unbound::shell {
namespace {

/// \brief The cap reason line for a refusal of `suit` for `team`: app::suitCapReasonText of the
///   suit's thirds in view.match, the cap measured as ui::suitAllowedForTeam does
///   (ui::suitCapTeamSize) and the count of other bodies already in the suit on `team`.
std::string capReason(SessionView const& view, std::uint8_t team, suit::SuitType suit) {
    std::uint8_t const thirds = view.match.suit_cap_thirds[static_cast<std::size_t>(suit)];
    std::size_t const team_size = ui::suitCapTeamSize(
        view.match, ui::localBodyTeam(view.local.has_body, view.local.state), team);
    return app::suitCapReasonText(suit, thirds, suitCap(thirds, team_size),
                                  ui::bodiesInSuit(*view.others, team, suit));
}

/// \brief Forgets the spot (remembered_spawn, reopen_with_spot) when the funnel's team is no
///   longer `team_before`.
void forgetSpotOnTeamChange(FunnelState& state, std::optional<std::uint8_t> team_before) {
    if (state.join_funnel.team == team_before) return;
    state.remembered_spawn.reset();
    state.reopen_with_spot = false;
}

/// \brief A team pick: the funnel's settled team only closes the team panel; an accepted other
///   pick closes it, forgets the spot on a team change and issues its TeamRequest.
void pickTeam(FunnelState& state, std::uint8_t team, RequestState& ids, ShellRequests& requests) {
    ui::JoinFunnel const& funnel = state.join_funnel;
    if (funnel.team == team && !funnel.watching && !funnel.auto_pending) {
        state.team_panel_open = false;
        if (funnel.roles) state.join_funnel.role.reset();
        return;
    }
    std::optional<std::uint8_t> const team_before = funnel.team;
    if (!ui::pickTeam(&state.join_funnel, team)) return;
    state.team_panel_open = false;
    forgetSpotOnTeamChange(state, team_before);
    issue(ids, requests,
          TeamRequest{0, team, /*spectate=*/false, /*auto_pick=*/false, PlayerRole::k_flex});
}

/// \brief A role pick for the funnel's team: an accepted one issues the team with the role.
void pickRole(FunnelState& state, PlayerRole role, RequestState& ids, ShellRequests& requests) {
    if (!ui::pickRole(&state.join_funnel, role)) return;
    issue(ids, requests,
          TeamRequest{0, *state.join_funnel.team, /*spectate=*/false, /*auto_pick=*/false, role});
}

/// \brief An auto-team request: the funnel waits for the server's answer.
void requestAutoTeam(FunnelState& state, RequestState& ids, ShellRequests& requests) {
    ui::requestAutoTeam(&state.join_funnel);
    state.team_panel_open = false;
    issue(ids, requests,
          TeamRequest{0, 0, /*spectate=*/false, /*auto_pick=*/true, PlayerRole::k_flex});
}

/// \brief A spectate request: the funnel parks watching, except for a current duelist, whose
///   request is a forfeit the server answers (its promotion moves the player to spectators). A
///   bodiless non-duelist on the spawn screen leaves it at once (leaveSpawnPicks, k_playing), also
///   when already watching, where no watch start would end it.
void requestSpectate(FunnelState& state, ScreenState& screen, SessionView const& view,
                     RequestState& ids, ShellRequests& requests) {
    bool const duelist = ui::isLocalDuelist(view.match);
    if (!duelist) ui::pickWatch(&state.join_funnel);
    state.team_panel_open = false;
    if (!duelist && !view.local.has_body && screen.app_mode == AppMode::k_birds_eye_select_spawn) {
        leaveSpawnPicks(state);
        screen.app_mode = AppMode::k_playing;
    }
    issue(ids, requests, TeamRequest{0, 0, /*spectate=*/true});
}

/// \brief Confirms the remembered spot, when there is one.
void confirmRemembered(FunnelState& state, ScreenState& screen, DeathState& death,
                       FrameInputs const& in, FunnelContext const& context, RequestState& ids,
                       ShellRequests& requests) {
    if (!state.remembered_spawn.has_value()) return;
    Slice const spot = *state.remembered_spawn;
    confirmRespawn(state, screen, death, in, context, spot.origin, spot.direction, ids, requests,
                   AfterPick::k_close);
}

}  // namespace

ui::FunnelPanels funnelPanelsOf(FunnelState const& state, ShellSession const& session) {
    return ui::funnelPanels(
        ui::FunnelPanelInputs{state.join_funnel, state.team_panel_open, !session.tutorial_active});
}

ui::FunnelColumnLayout funnelColumnLayoutFor(float ui_width, std::uint8_t team_count, bool roles) {
    return ui::funnelColumnLayout(
        ui::ColumnFrame{ui_width - render::k_loadout_panel_margin_px,
                        render::k_loadout_panel_margin_px, render::k_funnel_dialog_width_px,
                        render::k_loadout_panel_margin_px},
        team_count, roles);
}

void beginFunnelFrame(FunnelState& state, ScreenState& screen, DeathState& death,
                      SessionView const& view, ShellSession const& session) {
    std::optional<std::uint8_t> const team_before = state.join_funnel.team;
    if (session.tutorial_active && !screen.spawn_screen_by_map_key) {
        screen.app_mode = AppMode::k_playing;
    }
    state.client_respawn_delay_s = view.session.respawn_delay_s;
    state.client_reservation_distance_m = view.session.spawn_reservation_distance_m;
    if (view.local.mode_changes != state.seen_mode_changes) {
        state.seen_mode_changes = view.local.mode_changes;
        std::uint8_t const team = state.join_funnel.watching
                                      ? k_spectator_team
                                      : state.join_funnel.team.value_or(k_spectator_team);
        bool const keep = teamKeptAcrossModeChange(view.match.mode, rulesFor(view.match.mode).life,
                                                   view.team_count, team);
        ui::resetFunnelForMode(&state.join_funnel, view.team_count, keep);
        forgetSpawnPicks(state, death);
        openSpawnScreen(death, screen, state);
    }
    ui::syncTeamCount(&state.join_funnel, view.team_count);
    if (view.match.mode_announced || session.tutorial_active) {
        ui::syncModeRoles(&state.join_funnel, view.match.mode_announced &&
                                                  modeHasRoles(view.match.mode) &&
                                                  !session.tutorial_active);
    }
    if (session.tutorial_active && ui::teamPlayable(view.local.server_team, view.team_count)) {
        state.join_funnel.team = view.local.server_team;
        state.join_funnel.loadout_confirmed = true;
        state.join_funnel.watching = false;
    }
    forgetSpotOnTeamChange(state, team_before);
}

void restartFunnelForMapChange(FunnelState& state, ScreenState& screen, DeathState& death) {
    ui::restartFunnelForMap(&state.join_funnel);
    forgetSpawnPicks(state, death);
    state.team_panel_open = false;
    openSpawnScreen(death, screen, state);
}

void followSessionMap(FunnelState& state, ScreenState& screen, SessionView const& view) {
    if (screen.app_mode != AppMode::k_connecting || view.session.map_name.empty()) return;
    screen.app_mode = AppMode::k_birds_eye_select_spawn;
    state.map_pan_active = false;
    state.team_panel_open = false;
    state.reopen_with_spot = false;
    state.map_view_reset_pending = true;
}

void confirmRespawn(FunnelState& state, ScreenState& screen, DeathState& death,
                    FrameInputs const& in, FunnelContext const& context, Vec3d const& point,
                    Vec3d const& direction, RequestState& ids, ShellRequests& requests,
                    AfterPick after) {
    if (in.view != nullptr && !in.view->local.has_body &&
        ui::teamOutOfLives(in.view->match, state.join_funnel.team.value_or(0))) {
        return;
    }
    if (in.view != nullptr) {
        std::uint8_t const team = state.join_funnel.team.value_or(0);
        suit::SuitType const suit = state.pending_loadout.suit;
        if (!ui::suitAllowedForTeam(
                in.view->match, ui::localBodyTeam(in.view->local.has_body, in.view->local.state),
                team, suit, ui::bodiesInSuit(*in.view->others, team, suit))) {
            state.loadout_notice = LoadoutNotice{app::suitFullText(suit), in.now_ns,
                                                 capReason(*in.view, team, suit), true};
            state.join_funnel.loadout_confirmed = false;
            return;
        }
    }
    bool const hold_until_release = in.view != nullptr && spawnHeld(in.view->local)
                                        ? in.view->local.state.spawn.hold_until_release
                                        : death.had_real_spawn;
    if (publishRespawn(state, screen, in, context, hold_until_release, point, direction, ids,
                       requests, after)) {
        noteRespawnPublished(death);
        if (after == AfterPick::k_close) screen.app_mode = AppMode::k_playing;
    }
}

bool chooseLoadout(FunnelState& state, DeathState& death, SessionView const& view,
                   std::optional<int> index, Loadout const& loadout) {
    std::uint8_t const team = state.join_funnel.team.value_or(0);
    if (!ui::suitAllowedForTeam(view.match,
                                ui::localBodyTeam(view.local.has_body, view.local.state), team,
                                loadout.suit, ui::bodiesInSuit(*view.others, team, loadout.suit))) {
        return false;
    }
    state.pending_loadout = loadout;
    state.pending_loadout_index = index;
    ++state.loadout_picks;
    ui::confirmLoadout(&state.join_funnel);
    if (spawnHeld(view.local) || death.awaiting_respawn || death.death_answer_pending) {
        death.loadout_repick_pending = true;
    } else if (view.local.has_body && view.local.state.live.vitals.armor > 0) {
        death.loadout_reservation_pending = true;
    }
    return true;
}

void chooseSavedLoadout(FunnelState& state, ScreenState& screen, DeathState& death,
                        SessionView const& view, int index, Loadout const& loadout,
                        std::string_view name, std::int64_t now_ns, bool auto_close,
                        bool tutorial) {
    bool const noticed = state.join_funnel.team.has_value() && !state.join_funnel.watching;
    if (!chooseLoadout(state, death, view, index, loadout)) {
        if (noticed) {
            state.loadout_notice =
                LoadoutNotice{app::loadoutRefusedText(name), now_ns,
                              capReason(view, *state.join_funnel.team, loadout.suit), true};
        }
        return;
    }
    if (noticed) {
        state.loadout_notice = LoadoutNotice{app::loadoutSelectedText(name), now_ns, {}, false};
    }
    if (screen.app_mode == AppMode::k_birds_eye_select_spawn &&
        ui::spawnScreenClosesOnPick(ui::FunnelPick::k_loadout, state.reopen_with_spot, auto_close,
                                    tutorial)) {
        state.spawn_exit_refused_at_ns.reset();
        leaveSpawnPicks(state);
        screen.app_mode = AppMode::k_playing;
    }
}

void applyFunnelCommand(FunnelState& state, ScreenState& screen, DeathState& death,
                        ShellCommand const& command, FrameInputs const& in,
                        FunnelContext const& context, RequestState& ids, ShellRequests& requests) {
    SessionView const& view = *in.view;
    bool const held = heldForRelease(view.local);
    bool const waiting = held || death.death_answer_pending;
    bool const alive = state.join_funnel.has_body && !held;
    std::visit(
        [&](auto const& c) {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, PickTeam>) {
                pickTeam(state, c.team, ids, requests);
            } else if constexpr (std::is_same_v<T, AutoTeam>) {
                requestAutoTeam(state, ids, requests);
            } else if constexpr (std::is_same_v<T, PickRole>) {
                pickRole(state, c.role, ids, requests);
            } else if constexpr (std::is_same_v<T, Spectate>) {
                requestSpectate(state, screen, *in.view, ids, requests);
            } else if constexpr (std::is_same_v<T, RespawnKey>) {
                bool const on_spawn_screen = screen.app_mode == AppMode::k_birds_eye_select_spawn;
                if (waiting) {
                    if (on_spawn_screen || !held) {
                        leaveSpawnPicks(state);
                        screen.app_mode = AppMode::k_playing;
                        if (view.local.spawn_release_ready) {
                            releaseSpawn(death, screen, state, std::nullopt, ids, requests);
                        } else {
                            death.spawn_release_latched = true;
                        }
                    }
                } else if (on_spawn_screen && spawnHeld(view.local)) {
                    // A first spawn's countdown releases by itself: back to it, no new request.
                    leaveSpawnPicks(state);
                    screen.app_mode = AppMode::k_playing;
                } else if (state.join_funnel.has_body && !on_spawn_screen) {
                    issue(ids, requests, SuicideRequest{});
                } else if (ui::canRequestSpawn(state.join_funnel) &&
                           !state.join_funnel.auto_pending) {
                    confirmRemembered(state, screen, death, in, context, ids, requests);
                }
            } else if constexpr (std::is_same_v<T, MapKey>) {
                openSpawnScreen(death, screen, state);
                state.map_edit_mode =
                    ui::mapKeyReopen(alive && !spawnHeld(view.local)).preserve_body;
                state.reopen_with_spot =
                    ui::reopenWithSpot(state.join_funnel, state.remembered_spawn.has_value());
                screen.spawn_screen_by_map_key = true;
            } else if constexpr (std::is_same_v<T, SpawnScreenExit>) {
                ui::SpawnScreenExitInputs const inputs{
                    state.join_funnel.watching, ui::canRequestSpawn(state.join_funnel),
                    state.remembered_spawn.has_value(), alive, waiting};
                switch (ui::spawnScreenExit(inputs, c.key)) {
                    case ui::SpawnScreenExit::k_return:
                        state.spawn_exit_refused_at_ns.reset();
                        leaveSpawnPicks(state);
                        screen.app_mode = AppMode::k_playing;
                        break;
                    case ui::SpawnScreenExit::k_confirm:
                        confirmRemembered(state, screen, death, in, context, ids, requests);
                        break;
                    case ui::SpawnScreenExit::k_refuse:
                        state.spawn_exit_refused_at_ns = in.now_ns;
                        break;
                }
            } else if constexpr (std::is_same_v<T, MapPanStart>) {
                state.map_pan_active = true;
            } else if constexpr (std::is_same_v<T, MapPanEnd>) {
                state.map_pan_active = false;
            } else if constexpr (std::is_same_v<T, MapPress>) {
                if (c.pick && acceptSpawnPick(state, in, context, *c.pick)) {
                    state.spawn_veil_at_ns.reset();
                    state.pending_spawn_point = *c.pick;
                    if (in.session->net_mode != ShellNetMode::k_local && !context.free_heading) {
                        state.pending_spawn_point.y = 0.0;
                    }
                    state.drag_anchor_px_x = c.x;
                    state.drag_anchor_px_y = c.y;
                    state.have_live_pick = true;
                } else if (c.pick && state.spawn_pick_refused == SpawnPickRefusal::k_outside_zone) {
                    state.spawn_veil_at_ns = in.now_ns;
                }
            } else if constexpr (std::is_same_v<T, MapRelease>) {
                state.have_live_pick = false;
                float const dx = c.x - state.drag_anchor_px_x;
                float const dy = c.y - state.drag_anchor_px_y;
                float const moved_px = std::sqrt(dx * dx + dy * dy);
                Vec3d const direction =
                    ui::spawnDirectionFromDrag(state.pending_spawn_point, c.pick, moved_px);
                Vec3d const point = state.pending_spawn_point;
                AfterPick const after =
                    ui::spawnScreenClosesOnPick(ui::FunnelPick::k_spawn, state.reopen_with_spot,
                                                in.config->auto_close_spawn_screen,
                                                in.session->tutorial_active)
                        ? AfterPick::k_close
                        : AfterPick::k_keep_open;
                confirmRespawn(state, screen, death, in, context, point, direction, ids, requests,
                               after);
            }
        },
        command);
}

void applyFunnelPanelActions(FunnelState& state, ScreenState& screen, DeathState& death,
                             FrameInputs const& in, FunnelContext const& context, RequestState& ids,
                             ShellRequests& requests) {
    PanelActions const& actions = in.panel_actions;
    SessionView const& view = *in.view;
    state.hovered_team = actions.hovered_team;
    if (actions.open_team_panel &&
        funnelPanelsOf(state, *in.session).team == ui::PanelState::k_done) {
        state.team_panel_open = true;
    }
    if (actions.loadout_screen_select.has_value()) {
        static_cast<void>(chooseLoadout(state, death, view, actions.loadout_screen_select->index,
                                        actions.loadout_screen_select->loadout));
    }
    if (!in.session->tutorial_active) {
        if (actions.pick_team.has_value()) pickTeam(state, *actions.pick_team, ids, requests);
        if (actions.auto_team) requestAutoTeam(state, ids, requests);
        if (actions.pick_role.has_value()) pickRole(state, *actions.pick_role, ids, requests);
        if (actions.spectate) requestSpectate(state, screen, *in.view, ids, requests);
    }
    if (actions.funnel_loadout.has_value()) {
        chooseSavedLoadout(state, screen, death, view, actions.funnel_loadout->index,
                           actions.funnel_loadout->loadout, actions.funnel_loadout->name, in.now_ns,
                           in.config->auto_close_spawn_screen, in.session->tutorial_active);
    }
}

void syncFunnelFromView(FunnelState& state, SessionView const& view) {
    LocalPlayerView const& local = view.local;
    state.join_funnel.has_body = local.has_body;
    if (ui::teamPlayable(local.server_team, state.join_funnel.team_count)) {
        state.server_team = local.server_team;
    }
    std::optional<std::uint8_t> const team_before = state.join_funnel.team;
    if (ui::adoptServerTeam(&state.join_funnel, local.server_team)) state.team_panel_open = false;
    if (local.forced_team_moves != state.seen_forced_team_moves) {
        state.seen_forced_team_moves = local.forced_team_moves;
        if (ui::adoptForcedTeam(&state.join_funnel, local.server_team)) {
            state.team_panel_open = false;
        }
    }
    forgetSpotOnTeamChange(state, team_before);
}

void forgetLostSpot(FunnelState& state, SessionView const& view, GameMap const& map) {
    if (!state.remembered_spawn.has_value()) return;
    std::span<std::uint8_t const> const zone_owners = zoneOwnersForMap(view, map);
    if (zone_owners.empty()) return;
    Vec3d const& spot = state.remembered_spawn->origin;
    if (!spawnSpotLost(map, pickingTeam(state), zone_owners, spot.x, spot.y)) return;
    state.remembered_spawn.reset();
    state.reopen_with_spot = false;
}

void startWatching(FunnelState& state, ScreenState& screen) {
    state.map_edit_mode = false;
    screen.app_mode = AppMode::k_playing;
}

void endFunnelFrame(FunnelState& state, ScreenState const& screen) {
    if (screen.app_mode == AppMode::k_playing) {
        state.spawn_pick_refused = SpawnPickRefusal::k_none;
        state.spawn_veil_at_ns.reset();
    }
}

}  // namespace unbound::shell
