/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/bounds_grid_tuning.hpp"
#include "src/unbound/render/crosshair_gate.hpp"
#include "src/unbound/render/crosshair_weapon.hpp"
#include "src/unbound/render/hud.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/imgui_ui_scale.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/renderer.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/debug.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/projectile.hpp"

// The 2D (SDL_Renderer) backend behind the render:api Renderer seam: the slice
// side view + birds-eye map-select, owning the SDL_Renderer, the ImGui
// SDLRenderer3 backend, the pan/zoom camera, and the motion/projectile trail
// history. All the concrete render/ drawing calls live here, not in the shell.

namespace unbound {
namespace {

/// \brief Whether drawHudLayout draws a crosshair this frame for `hud`: `crosshair_hud`, a
///   crosshair set and a layout are present, the layout has an enabled `crosshair` element, and
///   the set resolves a non-empty group for `render::crosshairWeapon(hud.snapshot)` (none when
///   not `has_player_state`).
bool drawsCrosshair(HudState const& hud) {
    if (!hud.crosshair_hud || hud.crosshair == nullptr || hud.layout == nullptr) return false;
    if (!render::hasEnabledCrosshair(*hud.layout)) return false;
    std::optional<weapon::WeaponType> const weapon =
        hud.has_player_state ? std::optional{render::crosshairWeapon(hud.snapshot)} : std::nullopt;
    return !render::resolveCrosshairGroup(*hud.crosshair, weapon).empty();
}

[[nodiscard]] SDL_FColor toFColor(RenderColor c) { return SDL_FColor{c.r, c.g, c.b, c.a}; }
[[nodiscard]] SDL_Color toColorU8(RenderColor c) {
    return SDL_Color{static_cast<Uint8>(c.r * 255.0f), static_cast<Uint8>(c.g * 255.0f),
                     static_cast<Uint8>(c.b * 255.0f), 255};
}
[[nodiscard]] double mmD(ExactLength v) { return static_cast<double>(toMillimeters(v)); }
[[nodiscard]] Vec3i toTrailVec3i(Vec3Point<ExactLength> const& p) {
    return Vec3i{toMillimeters(p.x), toMillimeters(p.y), toMillimeters(p.z)};
}

class Renderer2d final : public Renderer {
   public:
    Renderer2d(SDL_Window* window, int width, int height, int ui_scale_percent)
        : m_width(width),
          m_height(height),
          m_ui(render::uiViewport(width, height, ui_scale_percent)) {
        m_renderer = SDL_CreateRenderer(window, nullptr);
        if (m_renderer == nullptr) {
            throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
        }
        SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);  // fading trail
        ImGui_ImplSDL3_InitForSDLRenderer(window, m_renderer);
        ImGui_ImplSDLRenderer3_Init(m_renderer);
        m_camera = makeDefaultCamera(width, height);
    }

    ~Renderer2d() override {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        // ISSUE 26-12-29-01 Closing the 2D renderer can take seconds
        if (m_renderer != nullptr) SDL_DestroyRenderer(m_renderer);
    }

    Renderer2d(Renderer2d const&) = delete;
    Renderer2d& operator=(Renderer2d const&) = delete;

    /// \brief Forgets the map and returns every member but the window, the SDL renderer, the
    ///   ImGui backends, the size and the UI viewport to its freshly constructed value.
    void releaseMap() override {
        m_map = nullptr;
        m_ski_dish_hold = {};
        m_camera = makeDefaultCamera(m_width, m_height);
        m_birds_eye_fit = BirdsEyeCamera{};
        m_birds_eye_fit_unreserved = BirdsEyeCamera{};
        m_birds_eye_fit_reserves_funnel = true;
        m_birds_eye = BirdsEyeCamera{};
        m_map_view = {};
        m_min_ppm = 0.0;
        m_spawn_zone_fills.clear();
        m_overview_terrain = {};
        m_overview_structures = {};
        m_trail.clear();
        m_last_trail_tick_ns = -1;
        m_projectile_trails.clear();
        m_last_projectile_trail_tick_ns = -1;
        m_round_epoch = 0;
    }

    /// \brief The one 2D stage name, "overview and zones".
    [[nodiscard]] std::vector<std::string_view> mapStageNames() const override {
        return {k_stage_overview};
    }

    /// \brief The one 2D stage onto `map`: the bird's-eye fit, the minimum pixels per mm, the
    ///   spawn zone fills and the overview terrain and structures, then `map` is set.
    [[nodiscard]] std::vector<RendererMapStage> mapStages(GameMap const& map) override {
        return {{k_stage_overview, [this, &map] { buildOverviewStage(map); }}};
    }

    /// \brief Presents the ImGui draw data over a black clear.
    void drawLoadingFrame() override {
        ImGui::Render();
        SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 255);
        SDL_RenderClear(m_renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer);
        SDL_RenderPresent(m_renderer);
    }

    [[nodiscard]] bool supportsMouselook() const override { return false; }

    void setVsync(bool vsync) override {
        if (!SDL_SetRenderVSync(m_renderer, vsync ? 1 : SDL_RENDERER_VSYNC_DISABLED)) {
            std::fprintf(stderr, "[render] vsync change failed: %s\n", SDL_GetError());
        }
    }

    void beginFrame() override {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        render::applyUiViewport(m_ui);
        if (m_ui_mouse_override) {
            ImGui::GetIO().AddMousePosEvent(m_ui_mouse_override->first,
                                            m_ui_mouse_override->second);
        }
        ImGui::NewFrame();
    }

    void setUiMouseOverride(std::optional<std::pair<float, float>> ui_mouse) override {
        m_ui_mouse_override = ui_mouse;
    }

    [[nodiscard]] Vec3d aimWorldPosition(ViewMode /*view_mode*/, bool /*fly_active*/,
                                         Slice const& slice, float mouse_x,
                                         float mouse_y) override {
        return screenToWorld(m_camera, slice, mouse_x, mouse_y);
    }

    [[nodiscard]] std::optional<Vec3d> pickSpawnWorld(float mouse_x, float mouse_y) override {
        return clampToMap(birdsEyeScreenToWorld(m_birds_eye, mouse_x, mouse_y));
    }

    [[nodiscard]] std::optional<Ray3d> cursorRay(float /*x*/, float /*y*/) const override {
        return std::nullopt;
    }
    [[nodiscard]] double thirdPersonDistanceScale() const override { return 1.0; }

    void onMouseWheel(float wheel_y, ViewMode /*view_mode*/) override {
        applyZoom(&m_camera, wheel_y, m_min_ppm);
    }

    void onMapWheel(float wheel_y) override { render::zoomMapView(&m_map_view, wheel_y); }

    void onMapDrag(float dx_px, float dy_px) override {
        render::panMapView(&m_map_view, dx_px, dy_px, birdsEyeFit().pixels_per_mm,
                           m_map->width_m * 500.0, m_map->depth_m * 500.0);
    }

    void resetMapView() override { m_map_view = render::MapViewState{}; }

    /// \brief The whole-map fit the last frame drew with: m_birds_eye_fit, or
    ///   m_birds_eye_fit_unreserved while connecting.
    [[nodiscard]] BirdsEyeCamera const& birdsEyeFit() const {
        return m_birds_eye_fit_reserves_funnel ? m_birds_eye_fit : m_birds_eye_fit_unreserved;
    }

    void onSliceChanged(Slice const& slice) override {
        m_min_ppm = minPixelsPerMm(*m_map, slice, m_width);
        m_camera.pixels_per_mm = std::min(m_camera.pixels_per_mm, k_max_pixels_per_mm);
        m_camera.pixels_per_mm = std::max(m_camera.pixels_per_mm, m_min_ppm);
    }

    [[nodiscard]] std::vector<std::shared_ptr<profile::LiveProfile const>> workerProfiles()
        const override {
        return {};
    }

    [[nodiscard]] std::vector<profile::ThreadCapture> captureWorkers() override { return {}; }

    void clearTrails() override {
        m_trail.clear();
        m_last_trail_tick_ns = -1;
        m_projectile_trails.clear();
        m_last_projectile_trail_tick_ns = -1;
    }

    // ISSUE 26-08-04-02 2D backend gaps: spectator camera and marker beams
    void drawFrame(FrameScene const& s, HudState const& hud, ColorPalette const& palette) override {
        // Re-derived every frame from the whole-map fit and the current zoom/pan state, so both
        // drawSpawnMarkers and drawBirdsEyeView below (and the NEXT call to pickSpawnWorld) agree
        // on the exact same camera (render/renderer_api.hpp's one-frame-lag contract).
        m_birds_eye_fit_reserves_funnel = hud.app_mode != AppMode::k_connecting;
        m_birds_eye = applyMapView(birdsEyeFit(), m_map_view);
        PlayerState const& snapshot = s.ego;
        bool const playing = sceneShowsWorldState(s);
        SDL_FColor const player_effect_color = toFColor(s.ego_colors.effect);

        // Camera + trail bookkeeping (presentation-only, tick-gated).
        double const slice_coord = sliceCoordinate(s.slice, mmD(snapshot.live.body.position.x),
                                                   mmD(snapshot.live.body.position.y));
        followCamera(&m_camera, slice_coord, mmD(snapshot.live.body.position.z), *m_map, s.slice,
                     m_width, m_height);
        updateTrails(s);

        WeaponAim const ego_aim = weaponAim(snapshot,
                                            roundedAimPoint(s.ego_aim_point.value_or(screenToWorld(
                                                m_camera, s.slice, s.mouse_x, s.mouse_y))),
                                            aimDirFromViewAngles(snapshot), s.aim_clamp);
        bool const ego_aims = playing && s.ego_has_body && !s.follow_active;

        // --- ImGui HUD overlays (composited over the world below) ---
        if (hud.show_debug_panel) drawPlayerDebugPanel(hud);
        int const ui_w = static_cast<int>(m_ui.width);
        int const ui_h = static_cast<int>(m_ui.height);
        drawProfilePanel(hud, ui_w, ui_h);
        // The three scene gates drawHudLayout reads (HudState::gameplay_hud/::aim_hud/::world_hud):
        // gameplay_hud is the condition the status bars/weapons/the speed bar draw under; aim_hud
        // needs the ego's own body (a spectator following a player gets no crosshair) and nothing
        // more, because the 2D side view has no mouselook view mode, free-fly or spawn-preview
        // camera to narrow it by (renderer3d_impl.cpp does); world_hud is the minimap's own gate,
        // wider than gameplay_hud (a free-flying spectator has no body yet still watches the
        // world). `hud` is `const&`, so a local copy carries them in. All three are additionally
        // ANDed with `!hudOverlaysHidden(hud)`: with a modal window up (settings/loadout/
        // connecting), the gameplay HUD hides under it rather than draw through it, and an
        // overlay-free picture (HudState::overlays_hidden) draws none of it.
        bool const overlays_hidden = hudOverlaysHidden(hud);
        HudState hud_for_layout = hud;
        hud_for_layout.gameplay_hud =
            !overlays_hidden && playing && (s.ego_has_body || s.follow_active);
        render::AimHudGates const aim_gates = render::aimHudGates2d(s, overlays_hidden, playing);
        hud_for_layout.aim_hud = aim_gates.aim_hud;
        hud_for_layout.crosshair_hud = aim_gates.crosshair_hud;
        hud_for_layout.world_hud = !overlays_hidden && playing;
        hud_for_layout.slice_view = true;
        hud_for_layout.crosshair_anchor_override =
            render::HudPoint{.x = s.mouse_x / m_ui.scale, .y = s.mouse_y / m_ui.scale};
        // The minimap heading tick's viewer override (HudState::viewer_heading_yaw_override): the
        // ego's own mouse-aim yaw (the 2D backend has no mouselook heading) while the ego itself
        // is the overview's viewer row, else the followed agent's replicated view yaw.
        std::optional<double> const own_heading_yaw =
            ego_aims ? std::optional<double>(std::atan2(ego_aim.frame.y, ego_aim.frame.x))
                     : std::nullopt;
        std::optional<std::uint16_t> const followed_view_yaw =
            (playing && s.follow_active)
                ? std::optional<std::uint16_t>(s.follow_state.live.look.view_yaw)
                : std::nullopt;
        hud_for_layout.viewer_heading_yaw_override =
            render::minimapViewerHeadingYaw(own_heading_yaw, followed_view_yaw);
        // World-anchored marks go into the ImGui background draw list before the HUD layout, so
        // the HUD covers them and every ImGui window covers both. A clean picture (a layout with
        // no enabled element, HudState::layout) draws none of them.
        bool const clean_picture = hud.layout != nullptr && !render::hasEnabledElement(*hud.layout);
        if (!clean_picture && playing && s.ego_has_body && s.debug_overlay)
            drawDebugVectors(m_camera, s.slice, snapshot,
                             agentDebugOf(s.agent_debug, snapshot.spawn.agent_id), m_ui.scale);
        if (!playing) drawSpawnMarkers(s);
        drawHudLayout(hud_for_layout, palette, m_ui.width, m_ui.height);
        if (drawsCrosshair(hud_for_layout) &&
            !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        }
        if (s.show_predicted_hit_marker)
            render::drawPredictedHitMarker(s.mouse_x / m_ui.scale, s.mouse_y / m_ui.scale);
        if (s.show_hit_marker)
            render::drawHitMarker(s.mouse_x / m_ui.scale, s.mouse_y / m_ui.scale,
                                  render::hitMarkerColor(s.hit_marker_blocked));
        if (s.show_scoreboard)
            render::drawScoreboard(s.scoreboard,
                                   {.list = s.spectators,
                                    .clickable = s.scoreboard_clickable,
                                    .start_open = s.spectators_start_open},
                                   s.match.mode, palette, ui_w, ui_h);
        ImGui::Render();

        // --- World ---
        SDL_SetRenderDrawColor(m_renderer, 20, 20, 30, 255);
        SDL_RenderClear(m_renderer);
        if (playing) {
            drawGround(m_renderer, m_camera, *m_map, s.slice, m_width, m_height);
            drawPlayBounds2D(m_renderer, m_camera, *m_map, s.slice, m_width, m_height,
                             s.ego_has_body, mmD(snapshot.live.body.position.x),
                             mmD(snapshot.live.body.position.y),
                             render::boundsGridDrawDistanceMm(s.bounds_grid_distance_m));
            drawStyledStructureSlices(m_renderer, m_camera, m_map->structures, s.slice,
                                      s.spawn_zone_effective_teams, palette,
                                      cameraSliceWindow(m_camera, m_width));
            drawDeployableSlices(m_renderer, m_camera, s.deployables, s.slice,
                                 tickFromNanos(s.pose_ns), s, palette);
            drawRubberPatches(m_renderer, m_camera, s.slice, s.rubber_patches, s.pose_ns);
            drawFlagSlices(m_renderer, m_camera, s, ego_aim, tickFromNanos(s.pose_ns), palette);
            drawCourseMarkerSlices(m_renderer, m_camera, s.course_markers, s.slice);
            if (s.ego_has_body) {
                drawTrail(m_renderer, m_camera, s.slice, m_trail, s.snapshot_ns,
                          snapshot.spawn.suit_type, player_effect_color);
            }
            // Other agents under the ego so the player's capsule stays on top. No local mouse to
            // read for them, so their held weapon aims at their own replicated aim point
            // (AgentLive::look, kinematics/weapon_pose.hpp's weaponAimOf) -- the same source the 3D
            // backend uses for a remote's weapon boxes.
            for (RenderAgent const& agent : s.agents) {
                drawPlayer(m_renderer, m_camera, s.slice, *m_map, agent.state, agent.presentation,
                           weaponAimOf(agent.state, s.aim_clamp), tickFromNanos(s.pose_ns), s.flags,
                           s.flag_presentation, m_ski_dish_hold, agent.colors, agent.name.c_str());
            }
            // A spectator (or a dead/unspawned ego) has no capsule to draw. The ego's held weapon
            // aims at this frame's mouse-derived world point -- the same source
            // PlayerControls::aim_target is built from -- so it tracks the mouse instead of
            // trailing the movement heading.
            if (s.ego_has_body) {
                // ISSUE 26-07-20-00 Tilt capsule to half the attachment angle when wall-attached
                drawPlayer(m_renderer, m_camera, s.slice, *m_map, snapshot, s.ego_presentation,
                           ego_aim, tickFromNanos(s.pose_ns), s.flags, s.flag_presentation,
                           m_ski_dish_hold, s.ego_colors);
            }
            render::pruneSkiDishHold(m_ski_dish_hold);
            for (auto const& [id, entries] : m_projectile_trails) {
                drawProjectileTrail(m_renderer, m_camera, s.slice, entries, s.snapshot_ns, palette);
            }
            drawProjectiles(m_renderer, m_camera, s.slice, s.projectiles, s.snapshot_ns, palette);
            drawExplosions(m_renderer, m_camera, s.slice, s.explosions, s.snapshot_ns);
        } else {
            Vec3d const* live_pick = s.have_live_pick ? &s.live_pick_point : nullptr;
            drawBirdsEyeView(m_renderer, m_birds_eye, m_overview_terrain, *m_map, live_pick,
                             palette, s.show_spawn_zones ? &m_spawn_zone_fills : nullptr,
                             s.spawn_zone_team, hud.overview, &m_overview_structures,
                             s.spawn_zone_effective_teams, s.spawn_zone_own_dimmed,
                             s.spawn_zone_veil);
        }

        SDL_SetRenderScale(m_renderer, m_ui.scale, m_ui.scale);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer);
        SDL_SetRenderScale(m_renderer, 1.0f, 1.0f);
        if (m_screenshot_requested) {
            m_screenshot_requested = false;
            SDL_Surface* surface = SDL_RenderReadPixels(m_renderer, nullptr);
            if (surface) {
                SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
                if (rgba) {
                    auto* src = static_cast<std::uint8_t const*>(rgba->pixels);
                    int const bytes = rgba->h * rgba->pitch;
                    // Force alpha to 255.
                    std::vector<std::uint8_t> px(src, src + bytes);
                    for (int i = 3; i < bytes; i += 4) px[static_cast<std::size_t>(i)] = 255;
                    m_screenshot_result = std::make_unique<unbound::ScreenshotPixels>(
                        unbound::ScreenshotPixels{std::move(px), rgba->w, rgba->h});
                    SDL_DestroySurface(rgba);
                }
                SDL_DestroySurface(surface);
            }
        }
        if (m_capture_tag) {
            std::uint64_t const tag = *m_capture_tag;
            m_capture_tag.reset();
            bool captured = false;
            SDL_Surface* surface = SDL_RenderReadPixels(m_renderer, nullptr);
            if (surface) {
                SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
                if (rgba) {
                    auto frame = std::make_unique<unbound::CaptureFrame>();
                    frame->tag = tag;
                    frame->width = rgba->w;
                    frame->height = rgba->h;
                    frame->bgra = false;
                    auto const* src = static_cast<std::uint8_t const*>(rgba->pixels);
                    frame->data.reserve(static_cast<std::size_t>(rgba->w) *
                                        static_cast<std::size_t>(rgba->h) * 4);
                    for (int y = 0; y < rgba->h; ++y) {
                        auto const* row = src + static_cast<std::ptrdiff_t>(y) * rgba->pitch;
                        frame->data.insert(frame->data.end(), row, row + rgba->w * 4);
                    }
                    m_capture_ready.push_back(std::move(frame));
                    captured = true;
                    SDL_DestroySurface(rgba);
                }
                SDL_DestroySurface(surface);
            }
            if (!captured) ++m_capture_skipped;
        }
        SDL_RenderPresent(m_renderer);
    }

   private:
    [[nodiscard]] Vec3d clampToMap(Vec3d p) const {
        double const half_w = m_map->width_m * 1000.0 / 2.0;
        double const half_d = m_map->depth_m * 1000.0 / 2.0;
        p.x = std::clamp(p.x, -half_w, half_w);
        p.y = std::clamp(p.y, -half_d, half_d);
        return p;
    }

    void updateTrails(FrameScene const& s) {
        if (s.ego_has_body && s.snapshot_ns != m_last_trail_tick_ns) {
            m_trail.push_back(TrailEntry{s.snapshot_ns, toTrailVec3i(s.ego.live.body.position)});
            m_last_trail_tick_ns = s.snapshot_ns;
        }
        while (!m_trail.empty() &&
               s.snapshot_ns - m_trail.front().timestamp_ns >= k_trail_history_retention_ns) {
            m_trail.pop_front();
        }
        if (s.round_epoch != m_round_epoch) {
            m_projectile_trails.clear();
            m_round_epoch = s.round_epoch;
        }
        if (s.snapshot_ns != m_last_projectile_trail_tick_ns) {
            for (ProjectileState const& p : s.projectiles) {
                if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
                auto& trail = m_projectile_trails[p.spawn.id];
                if (trail.empty()) seedTrail(p, s.snapshot_ns);
                trail.push_back(
                    TrailEntry{s.snapshot_ns, toTrailVec3i(p.live.position), p.spawn.weapon,
                               static_cast<float>(outOfMapFade(p, tickFromNanos(s.snapshot_ns))),
                               p.spawn.owner, p.spawn.owner_team});
            }
            for (EndedRound const& r : s.ended_rounds) {
                mergeEndedRound(m_projectile_trails[r.id], r);
            }
            m_last_projectile_trail_tick_ns = s.snapshot_ns;
        }
        for (auto it = m_projectile_trails.begin(); it != m_projectile_trails.end();) {
            std::deque<TrailEntry>& entries = it->second;
            while (!entries.empty() &&
                   s.snapshot_ns - entries.front().timestamp_ns >= k_trail_history_retention_ns) {
                entries.pop_front();
            }
            if (entries.empty()) {
                it = m_projectile_trails.erase(it);
            } else {
                ++it;
            }
        }
    }

    /// \brief Seeds a just-first-seen projectile's (empty) trail so its streak always starts at
    ///   the true muzzle rather than only from the tick a viewer first draws it.
    /// \detail `p.live.prev_position` is the round's own pre-step position for whichever tick this
    ///   is the first one rendered on -- exactly the muzzle for a freshly-fired LOCAL round
    ///   (spawnFiredProjectile/spawnThrownProjectile place a round AT the muzzle, then step()
    ///   advances it the same tick), and the best available anchor for a round that already arrived
    ///   mid-flight (a remote shooter's fire event, delayed by RTT) -- so it is always pushed,
    ///   unconditionally. For the mid-flight case, back-extrapolating along the round's own
    ///   (constant) velocity additionally fills in the ticks between the true muzzle and this first
    ///   rendered tick, up to this kind's own trailWindowNsForProjectile, so the streak's fade-in
    ///   still reads as continuous instead of snapping in from `prev_position`.
    void seedTrail(ProjectileState const& p, std::int64_t now_ns) {
        std::int64_t const age_ns = now_ns - toNanos(p.spawn.spawn_timestamp);
        std::int64_t const window_ns = trailWindowNsForProjectile(projectileBody(p));
        int const seed_ticks =
            std::clamp(static_cast<int>(std::min(age_ns, window_ns) / k_physics_tick_ns), 0, 50);

        Vec3i const prev = toTrailVec3i(p.live.prev_position);
        double const vx = static_cast<double>(p.live.velocity.x.numerical_value_in(mm / s));
        double const vy = static_cast<double>(p.live.velocity.y.numerical_value_in(mm / s));
        double const vz = static_cast<double>(p.live.velocity.z.numerical_value_in(mm / s));
        double const tick_s = static_cast<double>(k_physics_tick_ns) / 1e9;

        auto& trail = m_projectile_trails[p.spawn.id];
        for (int i = seed_ticks; i >= 1; --i) {
            double const back_s = static_cast<double>(i) * tick_s;
            trail.push_back(
                TrailEntry{now_ns - (i + 1) * k_physics_tick_ns,
                           Vec3i{prev.x - static_cast<Millimeters>(std::llround(vx * back_s)),
                                 prev.y - static_cast<Millimeters>(std::llround(vy * back_s)),
                                 prev.z - static_cast<Millimeters>(std::llround(vz * back_s))},
                           p.spawn.weapon});
        }
        trail.push_back(TrailEntry{now_ns - k_physics_tick_ns, prev, p.spawn.weapon});
    }

    // ISSUE 26-08-04-04 Complete spawn-screen overview and markers
    void drawSpawnMarkers(FrameScene const& s) {
        // Birds-eye is north-up: world (x, y) maps to screen through overviewToScreen (world +y
        // is screen UP), the same mapping drawBirdsEyeView uses for every other overlay.
        ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
        render::OverviewView const view =
            birdsEyeOverviewView(m_birds_eye, m_map->width_m * 1000.0, m_map->depth_m * 1000.0);
        for (SpawnMarker const& m : s.spawn_markers) {
            render::OverviewScreenPoint const c =
                render::overviewToScreen(view, m.origin.x, m.origin.y);
            float const cx = c.x / m_ui.scale;
            float const cy = c.y / m_ui.scale;
            render::drawSpawnMarkerScreen(
                cx, cy,
                static_cast<float>(render::k_map_marker_radius_mm * m_birds_eye.pixels_per_mm) /
                    m_ui.scale,
                toColorU8(m.fill), toColorU8(m.ring), m.name.c_str(),
                static_cast<float>(m.direction.x), -static_cast<float>(m.direction.y));
            // Exclusion ring: a thin unfilled circle of the reservation's world radius, so a
            // same-side reservation nearby is never a surprise.
            if (m.exclusion_radius_mm > 0.0) {
                float const radius_px =
                    static_cast<float>(m.exclusion_radius_mm * m_birds_eye.pixels_per_mm) /
                    m_ui.scale;
                SDL_Color const ring = toColorU8(m.ring);
                ImU32 const ring_col =
                    IM_COL32(ring.r, ring.g, ring.b,
                             static_cast<int>(render::k_spawn_ghost_sphere_alpha * 255.0f));
                draw_list->AddCircle(ImVec2(cx, cy), radius_px, ring_col);
            }
        }
        // The live pick's heading arrow, from the crosshair drawBirdsEyeView draws at the pick to
        // the cursor.
        if (s.have_live_pick) {
            render::OverviewScreenPoint const pick =
                render::overviewToScreen(view, s.live_pick_point.x, s.live_pick_point.y);
            render::drawSpawnDragArrow(pick.x / m_ui.scale, pick.y / m_ui.scale,
                                       s.mouse_x / m_ui.scale, s.mouse_y / m_ui.scale,
                                       k_birds_eye_live_pick_arm_px);
        }
    }

    static constexpr std::string_view k_stage_overview = "overview and zones";

    /// \brief Builds everything the 2D view derives from `map`, then sets it as this renderer's
    ///   map.
    void buildOverviewStage(GameMap const& map) {
        m_birds_eye_fit = makeBirdsEyeCamera(map, m_width, m_height, m_ui.scale);
        m_birds_eye_fit_unreserved = makeBirdsEyeCamera(map, m_width, m_height, m_ui.scale, false);
        m_birds_eye = m_birds_eye_fit;
        m_min_ppm = minPixelsPerMm(map, Slice{}, m_width);
        // Zones are static map data: tessellated once per map (the same build the 3D path drapes
        // over the ground).
        m_spawn_zone_fills = render3d::buildSpawnZoneFills(map);
        // The bird's-eye's terrain shading -- built once per map (never re-sampled per frame), the
        // same grid the HUD minimap and the browser watch view draw.
        m_overview_terrain =
            buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells);
        // ISSUE 26-12-21-12 The 2D bird's-eye view draws a corner bend as its bounding square
        // The map's visible structure footprints -- built once per map, like the terrain.
        m_overview_structures = buildOverviewStructures(map);
        m_map = &map;
    }

    SDL_Window* m_window = nullptr;
    SDL_Renderer* m_renderer = nullptr;
    GameMap const* m_map = nullptr;
    render::SkiDishHold m_ski_dish_hold;
    int m_width = 0;
    int m_height = 0;
    std::optional<std::pair<float, float>> m_ui_mouse_override;
    render::UiViewport m_ui;  // the logical UI viewport of the m_width x m_height drawable
    Camera m_camera;
    BirdsEyeCamera m_birds_eye_fit;               // the whole-map fit, built once per map
    BirdsEyeCamera m_birds_eye_fit_unreserved;    // the same fit with no funnel column reserved
    bool m_birds_eye_fit_reserves_funnel = true;  // false while connecting (no funnel column)
    BirdsEyeCamera m_birds_eye;  // applyMapView(birdsEyeFit(), m_map_view), refreshed per frame
    render::MapViewState m_map_view;
    double m_min_ppm = 0.0;
    std::vector<render3d::SpawnZoneFill> m_spawn_zone_fills;
    OverviewTerrain m_overview_terrain;
    OverviewStructures m_overview_structures;

    std::deque<TrailEntry> m_trail;
    std::int64_t m_last_trail_tick_ns = -1;
    std::map<std::uint64_t, std::deque<TrailEntry>> m_projectile_trails;
    std::int64_t m_last_projectile_trail_tick_ns = -1;
    std::uint64_t m_round_epoch = 0;
};

}  // namespace

std::unique_ptr<Renderer> create2dRenderer(void* window, int width, int height,
                                           int ui_scale_percent) {
    return std::make_unique<Renderer2d>(static_cast<SDL_Window*>(window), width, height,
                                        ui_scale_percent);
}

std::unique_ptr<Renderer> create2dRenderer(void* window, GameMap const& map, int width, int height,
                                           int ui_scale_percent) {
    std::unique_ptr<Renderer> renderer = create2dRenderer(window, width, height, ui_scale_percent);
    for (RendererMapStage const& stage : renderer->mapStages(map)) stage.run();
    return renderer;
}

}  // namespace unbound
