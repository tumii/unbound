#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/render/hud.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/renderer.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/overview_terrain.hpp"

// The 2D (SDL_Renderer) backend behind the render:api Renderer seam: the slice
// side view + birds-eye map-select, owning the SDL_Renderer, the ImGui
// SDLRenderer3 backend, the pan/zoom camera, and the motion/projectile trail
// history. All the concrete render/ drawing calls live here, not in the shell.

namespace unbound {
namespace {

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
    Renderer2d(SDL_Window* window, GameMap const& map, int width, int height)
        : m_map(&map), m_width(width), m_height(height) {
        m_renderer = SDL_CreateRenderer(window, nullptr);
        if (m_renderer == nullptr) {
            throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
        }
        SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);  // fading trail
        ImGui_ImplSDL3_InitForSDLRenderer(window, m_renderer);
        ImGui_ImplSDLRenderer3_Init(m_renderer);
        m_camera = makeDefaultCamera(width, height);
        m_birds_eye_fit = makeBirdsEyeCamera(map, width, height);
        m_birds_eye = m_birds_eye_fit;
        m_min_ppm = minPixelsPerMm(map, Slice{}, width);
        // Zones are static map data: tessellated once, here (the same build the
        // 3D path drapes over the ground).
        m_spawn_zone_fills = render3d::buildSpawnZoneFills(map);
        // The bird's-eye's terrain shading -- built once here (never re-sampled per frame), the
        // same grid the HUD minimap and the browser watch view draw.
        m_overview_terrain =
            buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells);
        // The map's once-per-map visible structure footprints -- built once, like the terrain.
        m_overview_structures = buildOverviewStructures(map);
    }

    ~Renderer2d() override {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        if (m_renderer != nullptr) SDL_DestroyRenderer(m_renderer);
    }

    Renderer2d(Renderer2d const&) = delete;
    Renderer2d& operator=(Renderer2d const&) = delete;

    [[nodiscard]] bool supportsMouselook() const override { return false; }

    void beginFrame() override {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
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
        render::panMapView(&m_map_view, dx_px, dy_px, m_birds_eye_fit.pixels_per_mm,
                           m_map->width_m * 500.0, m_map->depth_m * 500.0);
    }

    void resetMapView() override { m_map_view = render::MapViewState{}; }

    void onSliceChanged(Slice const& slice) override {
        m_min_ppm = minPixelsPerMm(*m_map, slice, m_width);
        m_camera.pixels_per_mm = std::min(m_camera.pixels_per_mm, k_max_pixels_per_mm);
        m_camera.pixels_per_mm = std::max(m_camera.pixels_per_mm, m_min_ppm);
    }

    void clearTrails() override {
        m_trail.clear();
        m_last_trail_tick_ns = -1;
        m_projectile_trails.clear();
        m_last_projectile_trail_tick_ns = -1;
    }

    void drawFrame(FrameScene const& s, HudState const& hud) override {
        // Re-derived every frame from the whole-map fit and the current zoom/pan state, so both
        // drawSpawnMarkers and drawBirdsEyeView below (and the NEXT call to pickSpawnWorld) agree
        // on the exact same camera (render/renderer_api.hpp's one-frame-lag contract).
        m_birds_eye = applyMapView(m_birds_eye_fit, m_map_view);
        PlayerState const& snapshot = s.ego;
        bool const playing = sceneShowsWorldState(s);
        // Identity color from the roster, pulled toward the team hue when the
        // agent is on one (render/visuals.hpp owns the palette and the blend).
        SDL_FColor const player_color = teamTinted(toFColor(s.ego_body_color), s.ego.team_id);
        SDL_FColor const player_effect_color = toFColor(s.ego_effect_color);

        // Camera + trail bookkeeping (presentation-only, tick-gated).
        double const slice_coord =
            sliceCoordinate(s.slice, mmD(snapshot.body.position.x), mmD(snapshot.body.position.y));
        followCamera(&m_camera, slice_coord, mmD(snapshot.body.position.z), *m_map, s.slice,
                     m_width, m_height);
        updateTrails(s);

        WeaponAim const ego_aim = weaponAim(snapshot,
                                            roundedAimPoint(s.ego_aim_point.value_or(screenToWorld(
                                                m_camera, s.slice, s.mouse_x, s.mouse_y))),
                                            aimDirFromViewAngles(snapshot));
        resolveBodyMotions(s, ego_aim);
        bool const ego_aims = playing && s.ego_has_body && !s.follow_active;

        // --- ImGui HUD overlays (composited over the world below) ---
        if (hud.show_debug_panel) drawPlayerDebugPanel(hud);
        // The three scene gates drawHudLayout reads (HudState::gameplay_hud/::aim_hud/::world_hud):
        // gameplay_hud is the condition status bars/weapons/the speed bar used to draw under here
        // before they became layout elements; aim_hud needs the ego's own body (a spectator
        // following a player gets no crosshair) and nothing more, because the 2D side view has no
        // mouselook view mode, free-fly or spawn-preview camera to narrow it by
        // (renderer3d_impl.cpp does); world_hud is the minimap's own gate, wider than gameplay_hud
        // (a free-flying spectator has no body yet still watches the world). `hud` is `const&`, so
        // a local copy carries them in.
        // All three are additionally ANDed with `!hud.modal_open`: with a modal window up
        // (settings/loadout/connecting), the gameplay HUD hides under it rather than draw through
        // it (see HudState::modal_open's own doc).
        HudState hud_for_layout = hud;
        hud_for_layout.gameplay_hud =
            !hud.modal_open && playing && (s.ego_has_body || s.follow_active);
        hud_for_layout.aim_hud = !hud.modal_open && playing && s.ego_has_body;
        hud_for_layout.crosshair_hud = hud_for_layout.aim_hud;
        hud_for_layout.world_hud = !hud.modal_open && playing;
        hud_for_layout.slice_view = true;
        // The minimap heading tick's viewer override (HudState::viewer_heading_yaw_override): the
        // ego's own mouse-aim yaw (the 2D backend has no mouselook heading), only while the ego
        // itself is the overview's viewer row -- a followed remote has no aim direction to read and
        // keeps the velocity-derived heading regardless of this override.
        hud_for_layout.viewer_heading_yaw_override =
            ego_aims ? std::optional<double>(std::atan2(ego_aim.frame.y, ego_aim.frame.x))
                     : std::nullopt;
        drawHudLayout(hud_for_layout, m_width, m_height);
        if (s.show_hit_marker) render::drawHitMarker(s.mouse_x, s.mouse_y);
        if (s.show_scoreboard)
            render::drawScoreboard(s.scoreboard, s.match.mode, m_width, m_height);
        render::drawMatchHud(s.match, m_width, m_height);
        if (playing && s.ego_has_body && s.debug_overlay)
            drawDebugVectors(m_camera, s.slice, snapshot,
                             agentDebugOf(s.agent_debug, snapshot.agent_id));
        if (!playing) drawSpawnMarkers(s);
        ImGui::Render();

        // --- World ---
        SDL_SetRenderDrawColor(m_renderer, 20, 20, 30, 255);
        SDL_RenderClear(m_renderer);
        if (playing) {
            drawGround(m_renderer, m_camera, *m_map, s.slice, m_width, m_height);
            drawPlayBounds2D(m_renderer, m_camera, *m_map, s.slice, m_width, m_height,
                             s.ego_has_body, mmD(snapshot.body.position.x),
                             mmD(snapshot.body.position.y));
            drawStructureSlices(m_renderer, m_camera, m_map->structures, s.slice,
                                k_structure_slice_fill, k_structure_slice_outline);
            drawDeployableSlices(m_renderer, m_camera, s.deployables, s.slice,
                                 tickFromNanos(s.pose_ns));
            drawFlagSlices(m_renderer, m_camera, s.flag_stands, s.flags, s.slice, s.ego_has_body,
                           s.ego, ego_aim, s.agents, tickFromNanos(s.pose_ns), m_body_motion_hold);
            drawCourseMarkerSlices(m_renderer, m_camera, s.course_markers, s.slice);
            if (s.ego_has_body) {
                drawTrail(m_renderer, m_camera, s.slice, m_trail, s.snapshot_ns, snapshot.suit_type,
                          player_effect_color);
            }
            // Other agents under the ego so the player's capsule stays on top. No local mouse to
            // read for them, so their held weapon aims at their own replicated aim point
            // (PlayerState::look, physics/weapon_pose.hpp's weaponAimOf) -- the same source the 3D
            // backend uses for a remote's weapon boxes.
            for (RenderAgent const& agent : s.agents) {
                drawPlayer(m_renderer, m_camera, s.slice, *m_map, agent.state,
                           weaponAimOf(agent.state), tickFromNanos(s.pose_ns), s.flags,
                           m_ski_dish_hold,
                           heldBodyMotion(m_body_motion_hold, agent.state.agent_id),
                           teamTinted(toFColor(agent.body_color), agent.state.team_id),
                           agent.name.c_str(), toFColor(agent.effect_color), s.suit_model);
            }
            // A spectator (or a dead/unspawned ego) has no capsule to draw. The ego's held weapon
            // aims at this frame's mouse-derived world point -- the same source
            // PlayerControls::aim_target is built from -- so it tracks the mouse instead of
            // trailing the movement heading.
            if (s.ego_has_body) {
                drawPlayer(m_renderer, m_camera, s.slice, *m_map, snapshot, ego_aim,
                           tickFromNanos(s.pose_ns), s.flags, m_ski_dish_hold,
                           heldBodyMotion(m_body_motion_hold, snapshot.agent_id), player_color,
                           s.ego_name.c_str(), player_effect_color, s.suit_model);
            }
            render::pruneSkiDishHold(m_ski_dish_hold);
            updateDebris(s, ego_aim, player_color, player_effect_color);
            for (auto const& [id, entries] : m_projectile_trails) {
                drawProjectileTrail(m_renderer, m_camera, s.slice, entries, s.snapshot_ns);
            }
            drawProjectiles(m_renderer, m_camera, s.slice, s.projectiles, s.snapshot_ns);
            drawExplosions(m_renderer, m_camera, s.slice, s.explosions, s.snapshot_ns);
        } else {
            Vec3d const* live_pick = s.have_live_pick ? &s.live_pick_point : nullptr;
            drawBirdsEyeView(m_renderer, m_birds_eye, m_overview_terrain, *m_map, live_pick,
                             s.mouse_x, s.mouse_y,
                             s.show_spawn_zones ? &m_spawn_zone_fills : nullptr, s.spawn_zone_team,
                             hud.overview, &m_overview_structures, s.spawn_zone_effective_teams);
        }

        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer);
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
        SDL_RenderPresent(m_renderer);
        pruneBodyMotionHold(m_body_motion_hold);
    }

   private:
    /// \brief Resolves this frame's body motion of every drawn suit into `m_body_motion_hold`
    ///   (PLAN-body-motion): when `s.body_motion`, `resolveBodyMotion` at `s.pose_ns` once for the
    ///   ego (when `s.ego_has_body`, with `ego_aim`) and once for every `s.agents` entry (with
    ///   `weaponAimOf`, the aim it is drawn with); otherwise the hold is emptied, so every suit is
    ///   drawn with the zero motion.
    void resolveBodyMotions(FrameScene const& s, WeaponAim const& ego_aim) {
        if (!s.body_motion) {
            m_body_motion_hold.clear();
            return;
        }
        if (s.ego_has_body) {
            static_cast<void>(resolveBodyMotion(m_body_motion_hold, s.ego, ego_aim, s.pose_ns));
        }
        for (RenderAgent const& agent : s.agents) {
            static_cast<void>(resolveBodyMotion(m_body_motion_hold, agent.state,
                                                weaponAimOf(agent.state), s.pose_ns));
        }
    }

    /// \brief Advances `m_debris` to this frame and draws its pieces into the slice
    ///   (PLAN-death-debris).
    /// \detail When `s.death_debris` and `s.suit_model` is `k_body` or `k_mesh` (drawn as `k_body`
    ///   here): the suits of this frame (the
    ///   ego when `s.ego_has_body`, with `ego_aim` and the ego colours; every `s.agents` entry with
    ///   `weaponAimOf`, its team-tinted colour and its effect colour; each with `heldBodyMotion`)
    ///   go to `updateDebrisField` with `s.explosions`, `s.pose_ns` and `s.round_epoch`, then
    ///   `drawDebris` draws the pieces. Otherwise the field is cleared, so switching back on
    ///   spawns nothing for the suits standing then.
    void updateDebris(FrameScene const& s, WeaponAim const& ego_aim, SDL_FColor ego_color,
                      SDL_FColor ego_effect_color) {
        if (!s.death_debris || s.suit_model == render::SuitModel::k_capsule) {
            render::clearDebrisField(m_debris);
            return;
        }
        auto const to_render = [](SDL_FColor c) { return RenderColor{c.r, c.g, c.b, c.a}; };
        std::vector<render::DebrisSuit> suits;
        suits.reserve(s.agents.size() + 1);
        if (s.ego_has_body) {
            suits.push_back(
                render::DebrisSuit{.state = s.ego,
                                   .aim = ego_aim,
                                   .motion = heldBodyMotion(m_body_motion_hold, s.ego.agent_id),
                                   .body_color = to_render(ego_color),
                                   .effect_color = to_render(ego_effect_color)});
        }
        for (RenderAgent const& agent : s.agents) {
            suits.push_back(render::DebrisSuit{
                .state = agent.state,
                .aim = weaponAimOf(agent.state),
                .motion = heldBodyMotion(m_body_motion_hold, agent.state.agent_id),
                .body_color =
                    to_render(teamTinted(toFColor(agent.body_color), agent.state.team_id)),
                .effect_color = agent.effect_color});
        }
        render::updateDebrisField(m_debris, suits, s.explosions, *m_map, s.pose_ns, s.round_epoch);
        drawDebris(m_renderer, m_camera, s.slice, m_debris.pieces, s.pose_ns);
    }

    [[nodiscard]] Vec3d clampToMap(Vec3d p) const {
        double const half_w = m_map->width_m * 1000.0 / 2.0;
        double const half_d = m_map->depth_m * 1000.0 / 2.0;
        p.x = std::clamp(p.x, -half_w, half_w);
        p.y = std::clamp(p.y, -half_d, half_d);
        return p;
    }

    void updateTrails(FrameScene const& s) {
        if (s.ego_has_body && s.snapshot_ns != m_last_trail_tick_ns) {
            m_trail.push_back(TrailEntry{s.snapshot_ns, toTrailVec3i(s.ego.body.position)});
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
                auto& trail = m_projectile_trails[p.id];
                if (trail.empty()) seedTrail(p, s.snapshot_ns);
                trail.push_back(
                    TrailEntry{s.snapshot_ns, toTrailVec3i(p.position), p.weapon,
                               static_cast<float>(outOfMapFade(p, tickFromNanos(s.snapshot_ns)))});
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
    ///   the true muzzle rather than only from the tick a viewer first draws it (2026-09-07
    ///   developer finding "render projectile trails FROM THE MUZZLE").
    /// \detail `p.prev_position` is the round's own pre-step position for whichever tick this is
    ///   the first one rendered on -- exactly the muzzle for a freshly-fired LOCAL round
    ///   (spawnFiredProjectile/spawnThrownProjectile place a round AT the muzzle, then step()
    ///   advances it the same tick), and the best available anchor for a round that already arrived
    ///   mid-flight (a remote shooter's fire event, delayed by RTT) -- so it is always pushed,
    ///   unconditionally. For the mid-flight case, back-extrapolating along the round's own
    ///   (constant) velocity additionally fills in the ticks between the true muzzle and this
    ///   first rendered tick, up to this kind's own trailWindowNsForProjectile, so the streak's
    ///   fade-in still reads as continuous instead of snapping in from `prev_position`.
    void seedTrail(ProjectileState const& p, std::int64_t now_ns) {
        std::int64_t const age_ns = now_ns - toNanos(p.spawn_timestamp);
        std::int64_t const window_ns = trailWindowNsForProjectile(projectileBody(p));
        int const seed_ticks =
            std::clamp(static_cast<int>(std::min(age_ns, window_ns) / k_physics_tick_ns), 0, 50);

        Vec3i const prev = toTrailVec3i(p.prev_position);
        double const vx = static_cast<double>(p.velocity.x.numerical_value_in(mm / s));
        double const vy = static_cast<double>(p.velocity.y.numerical_value_in(mm / s));
        double const vz = static_cast<double>(p.velocity.z.numerical_value_in(mm / s));
        double const tick_s = static_cast<double>(k_physics_tick_ns) / 1e9;

        auto& trail = m_projectile_trails[p.id];
        for (int i = seed_ticks; i >= 1; --i) {
            double const back_s = static_cast<double>(i) * tick_s;
            trail.push_back(
                TrailEntry{now_ns - (i + 1) * k_physics_tick_ns,
                           Vec3i{prev.x - static_cast<Millimeters>(std::llround(vx * back_s)),
                                 prev.y - static_cast<Millimeters>(std::llround(vy * back_s)),
                                 prev.z - static_cast<Millimeters>(std::llround(vz * back_s))},
                           p.weapon});
        }
        trail.push_back(TrailEntry{now_ns - k_physics_tick_ns, prev, p.weapon});
    }

    void drawSpawnMarkers(FrameScene const& s) {
        // Birds-eye is north-up: world (x, y) maps to screen through overviewToScreen (world +y
        // is screen UP), the same mapping drawBirdsEyeView uses for every other overlay.
        ImDrawList* draw_list = ImGui::GetForegroundDrawList();
        render::OverviewView const view =
            birdsEyeOverviewView(m_birds_eye, m_map->width_m * 1000.0, m_map->depth_m * 1000.0);
        for (SpawnMarker const& m : s.spawn_markers) {
            render::OverviewScreenPoint const c =
                render::overviewToScreen(view, m.origin.x, m.origin.y);
            float const cx = c.x;
            float const cy = c.y;
            render::drawSpawnMarkerScreen(
                cx, cy,
                static_cast<float>(render::k_map_marker_radius_mm * m_birds_eye.pixels_per_mm),
                toColorU8(m.fill), toColorU8(m.ring), m.name.c_str(),
                static_cast<float>(m.direction.x), -static_cast<float>(m.direction.y));
            // Exclusion ring: a thin unfilled circle of the reservation's world radius, so a
            // same-side reservation nearby is never a surprise.
            if (m.exclusion_radius_mm > 0.0) {
                float const radius_px =
                    static_cast<float>(m.exclusion_radius_mm * m_birds_eye.pixels_per_mm);
                SDL_Color const ring = toColorU8(m.ring);
                ImU32 const ring_col =
                    IM_COL32(ring.r, ring.g, ring.b,
                             static_cast<int>(render::k_spawn_ghost_sphere_alpha * 255.0f));
                draw_list->AddCircle(ImVec2(cx, cy), radius_px, ring_col);
            }
        }
    }

    SDL_Window* m_window = nullptr;
    SDL_Renderer* m_renderer = nullptr;
    GameMap const* m_map = nullptr;
    render::SkiDishHold m_ski_dish_hold;
    BodyMotionHold m_body_motion_hold;
    render::DebrisField m_debris;
    int m_width = 0;
    int m_height = 0;
    Camera m_camera;
    BirdsEyeCamera m_birds_eye_fit;  // the whole-map fit, built once at construction
    BirdsEyeCamera m_birds_eye;  // applyMapView(m_birds_eye_fit, m_map_view), refreshed per frame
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

std::unique_ptr<Renderer> create2dRenderer(void* window, GameMap const& map, int width,
                                           int height) {
    return std::make_unique<Renderer2d>(static_cast<SDL_Window*>(window), map, width, height);
}

}  // namespace unbound
