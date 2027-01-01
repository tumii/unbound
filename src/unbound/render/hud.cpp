/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/unbound/overview/overview.hpp"
#include "src/unbound/render/build_stamp_layout.hpp"
#include "src/unbound/render/compass_layout.hpp"
#include "src/unbound/render/crosshair_tilt.hpp"
#include "src/unbound/render/crosshair_weapon.hpp"
#include "src/unbound/render/feed_glyph.hpp"
#include "src/unbound/render/hud_bar_values.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_element_style.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/hud_row_geometry.hpp"
#include "src/unbound/render/hud_row_scale.hpp"
#include "src/unbound/render/hurt_ring.hpp"
#include "src/unbound/render/keycaps.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/overcharge_visual.hpp"
#include "src/unbound/render/profile_rows.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/score_clock.hpp"
#include "src/unbound/render/shield_regen.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/timeline_marker.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/render/weapon_pips.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {

static_assert(render::k_hud_max_team == k_max_teams);
static_assert(render::k_hud_weapons_max_rows == k_inventory_slot_count);

namespace {

/// \brief `color`'s r, g, b bytes as an ImU32 at `alpha` clamped to [0, 1] (rounded to the
///   nearest byte); `color.a` is ignored. The palette's own bytes, never a float round trip.
ImU32 colorU32FromPalette(Color const& color, float alpha) {
    return IM_COL32(color.r, color.g, color.b,
                    static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
}

/// \brief `weapon::color(weapon_type)` (the colour `render/visuals.hpp`'s `weaponColor` draws) as
/// an
///   opaque ImU32 -- the one shared weapon colour table, so the HUD and the world agree.
/// \todo ISSUE 26-12-08-17 dark weapon hues are hard to read on the HUD's dark strips
ImU32 imColorForWeapon(weapon::WeaponType weapon_type) {
    return colorU32FromPalette(weapon::color(weapon_type), 1.0f);
}

/// \brief `weapon::color(weapon_type)` as an opaque ImU32: the melee row's own bar/active-outline
///   colour -- cyan for the shock baton, `imColorForWeapon`'s light grey for the sword, unchanged.
ImU32 imColorForMeleeBlade(weapon::WeaponType weapon_type) {
    return colorU32FromPalette(weapon::color(weapon_type), 1.0f);
}

// The weapon-row dim grey a bar/pip reads while its own item is unavailable: the arm row while
// `isOvercharged` (see draw_arm_row's own \detail) and a shock-baton melee row while
// `snap.vitals.energy` is below the swing's own `energy_cost` (the row is "unavailable" for the
// same reason: the wielder cannot commit a swing right now).
constexpr ImU32 k_item_unavailable_color = IM_COL32(90, 90, 90, 255);

/// \brief Draws `fills.size()` pips filling `[bar_origin, bar_end]` left to right (k_pip_gap
///   apart), each filled to its own fraction from `fills` in `color_for(pip index)` and outlined
///   when `draw_box`; nothing for an empty `fills`.
/// \detail The pip rectangle loop the arm row's own grenade/mine pouch pip drawer uses, shared so
///   an ordinary weapon row (a magazine weapon, or the shotgun's fixed two-shell chamber,
///   render/weapon_pips.hpp's weaponRowPipFills) draws the same shape. `after_pip(pip index,
///   pip_origin, pip_end)` runs once per pip after its fill/box draw -- the arm row's own
///   crossed-out (already-placed) mine overlay, a no-op for every other caller.
template <typename ColorForPip, typename AfterPip>
void drawPipRow(ImDrawList* draw_list, ImVec2 bar_origin, ImVec2 bar_end,
                std::span<float const> fills, ColorForPip&& color_for, bool draw_box,
                AfterPip&& after_pip) {
    auto const pip_count = static_cast<std::uint8_t>(fills.size());
    if (pip_count == 0) return;
    constexpr float k_pip_gap = 3.0f;
    float const bar_w = bar_end.x - bar_origin.x;
    float const pip_w =
        (bar_w - k_pip_gap * static_cast<float>(pip_count - 1)) / static_cast<float>(pip_count);
    for (std::uint8_t p = 0; p < pip_count; ++p) {
        float const pip_x = bar_origin.x + static_cast<float>(p) * (pip_w + k_pip_gap);
        ImVec2 const pip_origin(pip_x, bar_origin.y);
        ImVec2 const pip_end(pip_x + pip_w, bar_end.y);
        draw_list->AddRectFilled(pip_origin, ImVec2(pip_origin.x + pip_w * fills[p], pip_end.y),
                                 color_for(p));
        if (draw_box) draw_list->AddRect(pip_origin, pip_end, IM_COL32(200, 200, 200, 255));
        after_pip(p, pip_origin, pip_end);
    }
}

/// \brief The plain-colour drawPipRow: every pip in `color`, no after-pip decoration -- an
///   ordinary weapon row shares one colour across its whole pip row.
void drawPipRow(ImDrawList* draw_list, ImVec2 bar_origin, ImVec2 bar_end,
                std::span<float const> fills, ImU32 color, bool draw_box) {
    drawPipRow(
        draw_list, bar_origin, bar_end, fills, [color](std::uint8_t) { return color; }, draw_box,
        [](std::uint8_t, ImVec2, ImVec2) {});
}

/// \brief Draws a translucent white progress bar over the left `fraction` of the row spanning
///   `[bar_origin, bar_end]`: the arm row's charge/cooldown overlay and an ordinary weapon row's
///   magazine-reload overlay (weaponRowReloadOverlay) share it.
/// \pre `fraction` in [0, 1].
void drawProgressOverlay(ImDrawList* draw_list, ImVec2 bar_origin, ImVec2 bar_end, float fraction) {
    draw_list->AddRectFilled(
        bar_origin, ImVec2(bar_origin.x + (bar_end.x - bar_origin.x) * fraction, bar_end.y),
        IM_COL32(255, 255, 255, 90));
}

/// \brief The grey "not ready" veil over a row's bar: fills `[bar_origin.x + width * readiness,
///   bar_end.x] x [bar_origin.y, bar_end.y]` in `render::k_not_ready_overlay_color`, so the grey
///   clears from the left as `readiness` rises.
/// \pre `readiness` in [0, 1] (`weaponRowReadiness`, `armRowReadiness`).
/// \todo ISSUE 26-10-03-03 Weapon-readiness and arm-ready art taste
void drawNotReadyOverlay(ImDrawList* draw_list, ImVec2 bar_origin, ImVec2 bar_end,
                         float readiness) {
    draw_list->AddRectFilled(
        ImVec2(bar_origin.x + (bar_end.x - bar_origin.x) * readiness, bar_origin.y), bar_end,
        render::k_not_ready_overlay_color);
}

}  // namespace

std::array<float, 5> grenadePipFills(PlayerState const& state) {
    std::array<float, 5> fills{};
    std::uint8_t const capacity = armCapacity(state.spawn.suit_type, state.live.arm.item);
    for (std::size_t i = 0; i < fills.size(); ++i) {
        if (i < state.live.arm.items_ready) {
            fills[i] = 1.0f;
        } else if (i == state.live.arm.items_ready && state.live.arm.items_ready < capacity) {
            double const remaining_ns =
                static_cast<double>(toNanos(state.live.arm.refill_remaining_ns));
            double const total_ns = static_cast<double>(toNanos(armReloadNs(state.live.arm.item)));
            fills[i] = total_ns > 0.0 ? static_cast<float>(1.0 - remaining_ns / total_ns) : 0.0f;
        }
    }
    return fills;
}

// The default HUD's minimap (top-left, offset 16,16, 180px tall) plus chat (top-left, offset
// 16,212, 240px tall) occupy the left edge down to y=452; this window defaults just below that
// band instead of ImGui's own top-left-ish first-use spot, which would sit on top of the minimap.
// ImGuiCond_FirstUseEver only seeds this on the very first appearance (no imgui.ini yet) -- a
// dragged window keeps its own spot.
constexpr float k_player_debug_default_x = 16.0f;
constexpr float k_player_debug_default_y = 468.0f;

namespace {

/// \brief One thread's section of the Profile window: header, frame plot and scope table, or
///   "<thread>: no data" for a null `live`.
void drawProfileSection(char const* thread_name, profile::LiveProfile const* live) {
    if (live == nullptr) {
        ImGui::Text("%s: no data", thread_name);
        return;
    }
    ImGui::TextUnformatted(render::profileHeader(live->summary).c_str());
    double const budget_ms = live->summary.budget_ns.has_value()
                                 ? static_cast<double>(*live->summary.budget_ns) / 1'000'000.0
                                 : 0.0;
    float const plot_max_ms = budget_ms > 0.0 ? static_cast<float>(2.0 * budget_ms) : FLT_MAX;
    ImGui::PushID(thread_name);
    ImGui::PlotLines("##frames", live->recent_frame_ms.data(),
                     static_cast<int>(live->recent_frame_ms.size()), 0, nullptr, 0.0f, plot_max_ms,
                     ImVec2(440.0f, 48.0f));
    if (ImGui::BeginTable("##scopes", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("scope", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("mean");
        ImGui::TableSetupColumn("p99");
        ImGui::TableSetupColumn("max");
        ImGui::TableSetupColumn("in %");
        ImGui::TableHeadersRow();
        for (render::ProfileRow const& row : render::profileRows(live->summary)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(row.label.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%.2f", row.mean_ms);
            ImGui::TableNextColumn();
            ImGui::Text("%.2f", row.p99_ms);
            ImGui::TableNextColumn();
            ImGui::Text("%.2f", row.max_ms);
            ImGui::TableNextColumn();
            ImGui::Text("%.0f", row.in_percent);
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
}

}  // namespace

void drawProfilePanel(HudState const& hud_state, int display_w, int display_h) {
    if (!hud_state.show_debug_panel ||
        (hud_state.main_profile == nullptr && hud_state.session_profile == nullptr &&
         hud_state.worker_profiles.empty())) {
        return;
    }
    render::ProfileWindowRect const rect = render::profileWindowRect(display_w, display_h);
    ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h), ImGuiCond_FirstUseEver);
    if (!hud_state.profile_expanded) ImGui::SetNextWindowCollapsed(true, ImGuiCond_Once);
    ImGui::Begin("Profile", nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    drawProfileSection("main", hud_state.main_profile.get());
    ImGui::Separator();
    drawProfileSection("session", hud_state.session_profile.get());
    for (std::shared_ptr<profile::LiveProfile const> const& worker : hud_state.worker_profiles) {
        ImGui::Separator();
        drawProfileSection(worker->summary.thread_name.c_str(), worker.get());
    }
    ImGui::End();
}

void drawPlayerDebugPanel(HudState const& hud_state) {
    PlayerState const& snapshot = hud_state.snapshot;

    ImGui::SetNextWindowPos(ImVec2(k_player_debug_default_x, k_player_debug_default_y),
                            ImGuiCond_FirstUseEver);
    ImGui::Begin("Player Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    auto const tab_flags = [&hud_state](DebugPanelTab tab) {
        return hud_state.debug_tab == tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    };
    if (ImGui::BeginTabBar("PlayerDebugTabs")) {
        if (ImGui::BeginTabItem("Player", nullptr, tab_flags(DebugPanelTab::k_player))) {
            if (!hud_state.has_player_state) {
                ImGui::TextUnformatted("spectating: free fly");
            } else {
                // "position: " and "velocity: " are both 10 characters, and
                // each value field is a fixed width -- with the default
                // (monospace) ImGui font, this keeps the x/y/z columns lined
                // up between the two rows.
                ImGui::Text(
                    "position: x=%7lld y=%7lld z=%7lld mm",
                    static_cast<long long>(snapshot.live.body.position.x.numerical_value_in(mm)),
                    static_cast<long long>(snapshot.live.body.position.y.numerical_value_in(mm)),
                    static_cast<long long>(snapshot.live.body.position.z.numerical_value_in(mm)));
                ImGui::Text("velocity: x=%7lld y=%7lld z=%7lld mm/s",
                            static_cast<long long>(
                                snapshot.live.body.velocity.x.numerical_value_in(mm / s)),
                            static_cast<long long>(
                                snapshot.live.body.velocity.y.numerical_value_in(mm / s)),
                            static_cast<long long>(
                                snapshot.live.body.velocity.z.numerical_value_in(mm / s)));
                ImGui::Text("grounded=%d jetting=%d", snapshot.live.body.grounded,
                            snapshot.live.body.jetting);
                std::string_view const current_weapon_name =
                    weapon::displayName(currentWeapon(snapshot));
                ImGui::Text("weapon: %.*s", static_cast<int>(current_weapon_name.size()),
                            current_weapon_name.data());
            }
            if (hud_state.app_mode == AppMode::k_birds_eye_select_spawn) {
                ImGui::TextColored(
                    ImVec4(1, 1, 0, 1),
                    "Click a spawn point on the map (drag to face, release to spawn).");
            }
            if (hud_state.app_mode != AppMode::k_playing &&
                hud_state.app_mode != AppMode::k_connecting) {
                std::string_view const pending_suit_name =
                    suit::displayName(hud_state.pending_suit_type);
                ImGui::TextColored(
                    ImVec4(1, 1, 0, 1), "Press 1-9 for a loadout, N to edit (current suit: %.*s)",
                    static_cast<int>(pending_suit_name.size()), pending_suit_name.data());
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Timing", nullptr, tab_flags(DebugPanelTab::k_timing))) {
            ImGui::Text("render fps: %.1f (physics fixed at 100 Hz)", hud_state.fps);
            if (hud_state.ping.available) {
                ImGui::Text("ping: %.0f ms", hud_state.ping.rtt_ms);
            } else {
                ImGui::Text("ping: local");
            }
            ImGui::Text("projectiles: %d", hud_state.projectile_count);
            for (auto const& [thread_name, live] :
                 {std::pair{"main", hud_state.main_profile.get()},
                  std::pair{"session", hud_state.session_profile.get()}}) {
                if (live == nullptr) {
                    ImGui::Text("%s: no data", thread_name);
                } else {
                    ImGui::TextUnformatted(render::profileHeader(live->summary).c_str());
                }
            }
            for (std::shared_ptr<profile::LiveProfile const> const& worker :
                 hud_state.worker_profiles) {
                ImGui::TextUnformatted(render::profileHeader(worker->summary).c_str());
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Controls", nullptr, tab_flags(DebugPanelTab::k_controls))) {
            ImGui::Text(
                "A/D move, Ctrl jump, Space ski, W/RMB jet (dir + 2x tap = dash), wheel "
                "zoom");
            ImGui::Text(
                "K: respawn (bird's-eye click spawn, click direction; right-click "
                "cancels)");
            ImGui::Text(
                "LMB: fire the current weapon toward the mouse cursor (hold for the "
                "chaingun)");
            ImGui::Text(
                "1/Del: melee, 2/End: chaingun, 3/PgDn: disc launcher, 4/Insert: grenade "
                "launcher, 5/Home: mortar");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

namespace {

ImU32 colorU32(render::HudColor const& c) { return IM_COL32(c.r, c.g, c.b, c.a); }

/// \brief The colour an element's border draws in: `hudElementBorderColor(e, palette, team)`.
ImU32 borderColorU32(ColorPalette const& palette, render::HudElement const& e, std::uint8_t team) {
    return colorU32(render::hudElementBorderColor(e, palette, team));
}

/// \brief `borderColorU32` for the local team (`hud_state.local_team`).
ImU32 borderColorU32(HudState const& hud_state, ColorPalette const& palette,
                     render::HudElement const& e) {
    return borderColorU32(palette, e, hud_state.local_team);
}

// ISSUE 26-10-30-00 Teamless ego: HUD panels turn light and their text nearly vanishes
/// \brief The colour an element's background fills in: `hudElementBgColor(e, palette, team)`.
ImU32 bgColorU32(ColorPalette const& palette, render::HudElement const& e, std::uint8_t team) {
    return colorU32(render::hudElementBgColor(e, palette, team));
}

/// \brief `bgColorU32` for the local team (`hud_state.local_team`).
ImU32 bgColorU32(HudState const& hud_state, ColorPalette const& palette,
                 render::HudElement const& e) {
    return bgColorU32(palette, e, hud_state.local_team);
}

std::string capitalizedToken(std::string_view token) {
    std::string out(token);
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

ImVec2 calcTextSizeAt(char const* text, float font_px) {
    return ImGui::GetFont()->CalcTextSizeA(font_px, 1.0e9f, 0.0f, text);
}

void addTextAt(ImDrawList* draw_list, ImVec2 pos, ImU32 color, char const* text, float font_px) {
    draw_list->AddText(ImGui::GetFont(), font_px, pos, color, text);
}

// A fuller 1 px dark halo (both diagonal offsets, not just one), ALWAYS fully opaque regardless of
// `color`'s own alpha -- needed wherever a HUD text glyph can sit directly over bright sky (or a
// mid-tone structure face) through a translucent panel or none at all (the score element's
// digits/clock/carrier name, the compass bar's tick labels, the announce/eventlog feed lines, a
// status bar's inside value reading over its own fill -- a single fixed-alpha corner shadow
// measures too faint over the overcharge pulse's light yellow fill). The halo does not scale with
// the feed lines' age-faded alpha: that would collapse the outline exactly when a fading line needs
// it most (a "threw the flag" line, alpha 0.4/0.2 over a mid-tone structure face, measures under
// 1.2:1 contrast) -- `color`'s own alpha still fades, only the halo does not.
void addTextWithHalo(ImDrawList* draw_list, ImVec2 pos, ImU32 color, char const* text,
                     float font_px, ImU32 halo = IM_COL32(0, 0, 0, 255)) {
    addTextAt(draw_list, ImVec2(pos.x - 1.0f, pos.y - 1.0f), halo, text, font_px);
    addTextAt(draw_list, ImVec2(pos.x + 1.0f, pos.y + 1.0f), halo, text, font_px);
    addTextAt(draw_list, pos, color, text, font_px);
}

/// \brief Draws `text` at `pos` in `color` over a full 1 px opaque black outline: the text in
///   black at all eight 1 px neighbour offsets, then in `color` at `pos`.
void addTextWithOutline(ImDrawList* draw_list, ImVec2 pos, ImU32 color, char const* text,
                        float font_px) {
    ImU32 const outline = IM_COL32(0, 0, 0, 255);
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            addTextAt(draw_list,
                      ImVec2(pos.x + static_cast<float>(dx), pos.y + static_cast<float>(dy)),
                      outline, text, font_px);
        }
    }
    addTextAt(draw_list, pos, color, text, font_px);
}

// The extent every content-sized element type (render/hud_layout.hpp: fps, ping, text -- line and
// circle are positioned by their own from/to/radius tokens relative to the anchor, not by a
// bounding box) needs before resolveHudRect can place it; 0,0 for every other type (resolveHudRect
// then uses the element's own `size=` instead).
ImVec2 contentSizeFor(render::HudElement const& e) {
    switch (e.type) {
        case render::HudElementType::k_fps:
            return calcTextSizeAt("999 fps", e.font_px);
        case render::HudElementType::k_ping:
            return calcTextSizeAt("999 ms", e.font_px);
        case render::HudElementType::k_text:
            return calcTextSizeAt(e.text.c_str(), e.font_px);
        default:
            return ImVec2(0.0f, 0.0f);
    }
}

/// \brief Draws a white (alpha 220) dashed 1 px line across a bar's short axis at each of
///   `fractions` along its fill axis (2 px dash, 2 px gap): vertical lines measured from the left
///   edge for a `horizontal` bar, horizontal lines measured up from the bottom edge otherwise --
///   the same direction the bar fills.
void drawBarMarkers(ImDrawList* draw_list, ImVec2 origin, ImVec2 size,
                    std::span<float const> fractions, bool horizontal) {
    constexpr float k_dash_px = 2.0f;
    constexpr float k_gap_px = 2.0f;
    ImU32 const color = IM_COL32(255, 255, 255, 220);
    for (float const fraction : fractions) {
        if (horizontal) {
            float const x = std::floor(origin.x + size.x * fraction) - 0.5f;
            for (float y = origin.y; y < origin.y + size.y; y += k_dash_px + k_gap_px) {
                draw_list->AddLine(ImVec2(x, y),
                                   ImVec2(x, std::min(y + k_dash_px, origin.y + size.y)), color);
            }
        } else {
            float const y = std::floor(origin.y + size.y * (1.0f - fraction)) + 0.5f;
            for (float x = origin.x; x < origin.x + size.x; x += k_dash_px + k_gap_px) {
                draw_list->AddLine(ImVec2(x, y),
                                   ImVec2(std::min(x + k_dash_px, origin.x + size.x), y), color);
            }
        }
    }
}

/// \brief Draws a bar's body at `origin`/`size`: the dark track, the fill for `fraction` in
///   `fill_color` (from the left for a `horizontal` bar, from the bottom otherwise), then
///   `drawBarMarkers` at `markers`, then (when `box`) the light border on top.
void drawBarShape(ImDrawList* draw_list, ImVec2 origin, ImVec2 size, float fraction,
                  ImU32 fill_color, bool horizontal, bool box, std::span<float const> markers) {
    ImVec2 const end(origin.x + size.x, origin.y + size.y);
    draw_list->AddRectFilled(origin, end, IM_COL32(40, 40, 40, 200));
    if (horizontal) {
        draw_list->AddRectFilled(origin, ImVec2(origin.x + size.x * fraction, end.y), fill_color);
    } else {
        draw_list->AddRectFilled(ImVec2(origin.x, end.y - size.y * fraction), end, fill_color);
    }
    drawBarMarkers(draw_list, origin, size, markers, horizontal);
    if (box) draw_list->AddRect(origin, end, IM_COL32(200, 200, 200, 255));
}

// naturalBarColor keys off render::HudBarStat (render/hud_bar_values.hpp owns the fraction
// and label math; this stays here since it's an ImU32/ImGui-facing colour choice, not a pure
// reading).
ImU32 naturalBarColor(render::HudBarStat stat) {
    switch (stat) {
        case render::HudBarStat::k_shield:
            return IM_COL32(120, 220, 255, 255);
        case render::HudBarStat::k_energy:
            return IM_COL32(40, 150, 255, 255);
        case render::HudBarStat::k_speed:
            return IM_COL32(80, 180, 255, 255);
        case render::HudBarStat::k_arm:
            return imColorForWeapon(weapon::k_default_arm_throw);
        case render::HudBarStat::k_health:
            return IM_COL32(50, 230, 90, 255);
    }
    return IM_COL32(50, 230, 90, 255);
}

/// \brief Draws a pulsing outline around a shield bar's rect while the
///   shield is regenerating, a no-op otherwise.
/// \detail Gated by `render::shieldRegenerating` (shield_regen.hpp), the same gate a
///   DEPLOYABLE's own world-space shield-border blink uses (renderer.cpp's
///   `drawDeployableSlices`, suit_render.cpp's `shieldDrawBorder`) -- a suit's own world-space
///   shield border/shell does not blink at all (it fades from a block instead,
///   `render::shieldFlashAlpha`). The on/off phase is `(now / k_shield_blink_half_period_ns) % 2`,
///   the exact constant and formula the deployable border uses too, so this HUD bar and a
///   deployable's in-world border pulse in sync off the deterministic sim clock (not wall time).
void drawShieldRegenPulse(ImDrawList* draw_list, PlayerState const& snap, TickPoint now,
                          ImVec2 origin, ImVec2 size) {
    if (!render::shieldRegenerating(snap, now)) return;
    bool const blink_on = (toNanos(now) / k_shield_blink_half_period_ns) % 2 == 0;
    if (!blink_on) return;
    constexpr float k_regen_pulse_outset_px = 2.0f;
    constexpr float k_regen_pulse_thickness_px = 2.0f;
    constexpr ImU32 k_regen_pulse_color = IM_COL32(160, 230, 255, 220);
    draw_list->AddRect(
        ImVec2(origin.x - k_regen_pulse_outset_px, origin.y - k_regen_pulse_outset_px),
        ImVec2(origin.x + size.x + k_regen_pulse_outset_px,
               origin.y + size.y + k_regen_pulse_outset_px),
        k_regen_pulse_color, 0.0f, 0, k_regen_pulse_thickness_px);
}

/// \brief Draws a pulsing yellow overlay over `origin`/`size` while `snap` is overcharged, a no-op
///   otherwise.
/// \detail Gated by `render::overchargeBlinkOn(isOvercharged(snap), now)`
///   (overcharge_visual.hpp), the same gate the world-space overcharge border/shell (renderer.cpp's
///   drawPlayer, suit_render.cpp) uses -- so the HUD overlay and the suit's own blink pulse in sync
///   off the deterministic sim clock (not wall time). Unlike `drawShieldRegenPulse`'s outline-only
///   pulse, this fills the whole `origin`/`size` rect in `render::k_overcharge_color` at alpha
///   90/255, plus the same 2px/220 outline `drawShieldRegenPulse` uses, so the cue reads even where
///   the bar underneath is nearly empty.
void drawOverchargePulse(ImDrawList* draw_list, PlayerState const& snap, TickPoint now,
                         ImVec2 origin, ImVec2 size) {
    if (!render::overchargeBlinkOn(isOvercharged(snap), now)) return;
    ImU32 const fill_color = IM_COL32(render::k_overcharge_color.r, render::k_overcharge_color.g,
                                      render::k_overcharge_color.b, 90);
    ImU32 const outline_color = IM_COL32(render::k_overcharge_color.r, render::k_overcharge_color.g,
                                         render::k_overcharge_color.b, 220);
    draw_list->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), fill_color);
    constexpr float k_overcharge_pulse_outset_px = 2.0f;
    constexpr float k_overcharge_pulse_thickness_px = 2.0f;
    draw_list->AddRect(
        ImVec2(origin.x - k_overcharge_pulse_outset_px, origin.y - k_overcharge_pulse_outset_px),
        ImVec2(origin.x + size.x + k_overcharge_pulse_outset_px,
               origin.y + size.y + k_overcharge_pulse_outset_px),
        outline_color, 0.0f, 0, k_overcharge_pulse_thickness_px);
}

/// \brief Where screen angle `screen_angle_rad` (render/hurt_ring.hpp convention: clockwise from
///   screen-up) sits at radius `radius_px` around `center`.
/// \detail ImGui's own angle convention is clockwise-on-screen from screen-right (ImGui's y axis
///   points down), a quarter turn off ours, hence the `- pi/2`.
ImVec2 hurtRingPointAt(ImVec2 center, float radius_px, double screen_angle_rad) {
    double const imgui_theta = screen_angle_rad - std::numbers::pi / 2.0;
    return ImVec2(center.x + radius_px * static_cast<float>(std::cos(imgui_theta)),
                  center.y + radius_px * static_cast<float>(std::sin(imgui_theta)));
}

/// \brief Draws one vertex-coloured annulus mesh in `rgb`'s r, g, b (its alpha ignored) around
///   `center`: at screen angle `a` it spans radii `inner_px(a)` to `outer_px(a)` over
///   `render::k_hurt_ring_radial_rows` rows, the whole circle over
///   `render::k_hurt_ring_angular_segments` steps, and each vertex's alpha in [0, 1] is
///   `alpha_at(t, a)`, `t` its row's fraction from inner (0) to outer (1).
template <typename InnerFn, typename OuterFn, typename AlphaFn>
void drawRingMesh(ImDrawList* draw_list, ImVec2 center, Color const& rgb, InnerFn const& inner_px,
                  OuterFn const& outer_px, AlphaFn const& alpha_at) {
    ImVec2 const white_uv = ImGui::GetFontTexUvWhitePixel();
    int const radial_rows = render::k_hurt_ring_radial_rows;
    int const angular_segments = render::k_hurt_ring_angular_segments;
    auto const angle_at_seg = [&](int seg) {
        return -std::numbers::pi +
               2.0 * std::numbers::pi * static_cast<double>(seg) / angular_segments;
    };
    auto const vertex = [&](int row, double angle) {
        float const t = static_cast<float>(row) / static_cast<float>(radial_rows);
        float const inner = inner_px(angle);
        float const radius = inner + t * (outer_px(angle) - inner);
        float const alpha01 = alpha_at(t, angle);
        draw_list->PrimVtx(hurtRingPointAt(center, radius, angle), white_uv,
                           IM_COL32(rgb.r, rgb.g, rgb.b, static_cast<int>(alpha01 * 255.0f)));
    };
    draw_list->PrimReserve(radial_rows * angular_segments * 6, radial_rows * angular_segments * 6);
    for (int row = 0; row < radial_rows; ++row) {
        for (int seg = 0; seg < angular_segments; ++seg) {
            double const angle0 = angle_at_seg(seg);
            double const angle1 = angle_at_seg(seg + 1);
            vertex(row, angle0);
            vertex(row, angle1);
            vertex(row + 1, angle1);
            vertex(row, angle0);
            vertex(row + 1, angle1);
            vertex(row + 1, angle0);
        }
    }
}

/// \brief Draws the overcharge ring and the hurt ring (render/hurt_ring.hpp) centred on
///   `center`, sized off `render::ringLayout(viewport_h)`, as two separate meshes on either side
///   of the shared border.
/// \detail The overcharge ring (colour `render::k_overcharge_color`) spans [border - width,
///   border] with alpha `render::overchargeRingVertexAlpha(overcharge_alpha, t)`,
///   `overcharge_alpha = render::overchargeRingAlpha(isOvercharged(snap), alive)` and `alive =
///   snap.vitals.armor > 0`; it draws on every frame of an overcharge and not at all while
///   `overcharge_alpha` is 0. The hurt ring (always `render::k_hurt_ring_color`, also while
///   overcharged) spans [border, `render::hurtRingOuterPx`] with alpha
///   `render::hurtRingVertexAlpha(hurtRingAlpha(snap.vitals.last_damage, alive, now), weight, t)`,
///   `weight` `render::hurtArcWeight` against the bearing `render::hurtArcScreenAngle` derives from
///   `yawFromQuantum(presentation.last_damage_yaw)` and `*view_yaw_rad`; without a view yaw (the 2D
///   slice view) the weight is 1 and the outer radius `render::hurtRingRestOuterPx` uniformly. It
///   draws nothing while `hurtRingAlpha` is 0.
/// \todo ISSUE 26-09-20-09 Hurt ring and overcharge ring legibility, colour roles, cleanup
void drawDamageRings(ImDrawList* draw_list, PlayerState const& snap,
                     AgentPresentation const& presentation, TickPoint now, ImVec2 center,
                     float viewport_h, std::optional<double> view_yaw_rad) {
    render::RingLayout const layout = render::ringLayout(viewport_h);
    bool const alive = snap.live.vitals.armor > 0;
    float const overcharge_alpha = render::overchargeRingAlpha(isOvercharged(snap), alive);
    if (overcharge_alpha > 0.0f) {
        drawRingMesh(
            draw_list, center, render::k_overcharge_color,
            [&](double) { return layout.border_px - layout.width_px; },
            [&](double) { return layout.border_px; },
            [&](float t, double) {
                return render::overchargeRingVertexAlpha(overcharge_alpha, t);
            });
    }
    float const ring_alpha = render::hurtRingAlpha(snap.live.vitals.last_damage, alive, now);
    if (ring_alpha <= 0.0f) return;
    double const arc_center_rad =
        view_yaw_rad.has_value() ? render::hurtArcScreenAngle(
                                       yawFromQuantum(presentation.last_damage_yaw), *view_yaw_rad)
                                 : 0.0;
    drawRingMesh(
        draw_list, center, render::k_hurt_ring_color, [&](double) { return layout.border_px; },
        [&](double angle) {
            return view_yaw_rad.has_value() ? render::hurtRingOuterPx(layout, angle, arc_center_rad)
                                            : render::hurtRingRestOuterPx(layout);
        },
        [&](float t, double angle) {
            float const weight =
                view_yaw_rad.has_value() ? render::hurtArcWeight(angle, arc_center_rad) : 1.0f;
            return render::hurtRingVertexAlpha(ring_alpha, weight, t);
        });
}

/// \brief The font size a `bar` or `weapons` element scales its rows by: `e.font_px`, or
///   render::k_hud_row_full_font_px when that is 0 or less.
float rowFontPx(render::HudElement const& e) {
    return e.font_px > 0.0f ? e.font_px : render::k_hud_row_full_font_px;
}

// ISSUE 26-10-29-14 Weapon panel empty band; Energy bar tick past its end
void drawBarElement(HudState const& hud_state, render::HudRect const& rect,
                    render::HudElement const& e) {
    if (!hud_state.has_player_state) return;
    PlayerState const& snap = hud_state.snapshot;
    render::HudRowMetrics const metrics = render::hudRowMetrics(rowFontPx(e));
    float const fraction = render::hudBarFraction(e.stat, snap);
    ImU32 const color = e.color != render::HudColor{255, 255, 255, 255} ? colorU32(e.color)
                                                                        : naturalBarColor(e.stat);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    // The stat's own name, LEFT-aligned at rect.x directly above the bar's rect (weapon-row names
    // stay right-aligned, drawWeaponsElement's own draw_row) -- the same caption font/gap a weapon
    // row's own name uses at the same `font=` (render/hud_row_scale.hpp), so a status bar reads as
    // a weapon row rather than a bare, unlabeled strip. Captions stay left-aligned, so this only
    // centres a caption that is itself wider than the bar (e.g. "Speed" over the 28px speed bar),
    // which would otherwise overhang past the bar's right edge into a neighbouring element
    // regardless of alignment. A horizontal bar too narrow for its name, the gap and its value
    // drops the name (render::hudBarNameFits); the value always draws.
    std::string const name = render::hudBarStatName(e.stat);
    ImVec2 const name_size = calcTextSizeAt(name.c_str(), metrics.caption_font_px);
    std::string const value_text = render::hudBarValueText(e.stat, snap, hud_state.speed_unit);
    float const value_w =
        value_text.empty() ? 0.0f : calcTextSizeAt(value_text.c_str(), metrics.value_font_px).x;
    bool const name_fits = !e.horizontal || render::hudBarNameFits(rect.w, name_size.x, value_w);
    if (e.label && name_fits) {
        float const name_x = name_size.x > rect.w ? rect.x + (rect.w - name_size.x) / 2.0f : rect.x;
        ImVec2 const name_pos(name_x, rect.y - name_size.y - metrics.caption_gap_px);
        addTextAt(draw_list, name_pos, IM_COL32(255, 255, 255, 255), name.c_str(),
                  metrics.caption_font_px);
    }
    std::vector<float> const dash_markers = e.stat == render::HudBarStat::k_energy
                                                ? render::dashMarkerFractions(snap.spawn.suit_type)
                                                : std::vector<float>{};
    drawBarShape(draw_list, ImVec2(rect.x, rect.y), ImVec2(rect.w, rect.h), fraction, color,
                 e.horizontal, e.box, dash_markers);
    if (e.stat == render::HudBarStat::k_shield) {
        drawShieldRegenPulse(draw_list, snap, hud_state.now, ImVec2(rect.x, rect.y),
                             ImVec2(rect.w, rect.h));
    }
    // The energy bar (why the pool is stuck) and a standalone `bar stat=arm` element if the layout
    // has one (the arm row inside `weapons` gets its own overlay in drawWeaponsElement below).
    if (e.stat == render::HudBarStat::k_energy || e.stat == render::HudBarStat::k_arm) {
        drawOverchargePulse(draw_list, snap, hud_state.now, ImVec2(rect.x, rect.y),
                            ImVec2(rect.w, rect.h));
    }
    // The numeric reading (e.g. "80/100") sits outside a horizontal bar's body (inside, it covered
    // the energy bar's dash markers): a horizontal bar draws it right-aligned on the caption row,
    // the same row as the left-aligned stat name, bottoms aligned just above the bar. A vertical
    // bar without markers (every stat but energy, e.g. the speed bar) sits INSIDE the bar body at
    // the bottom-right corner (inset HudRowMetrics::value_inset_px), directly above its unit
    // caption below the bar; a vertical energy bar, whose markers the value would cover, draws it
    // centred directly BELOW the bar instead (energy has no unit caption there). Empty for `k_arm`.
    // Haloed (addTextWithHalo).
    if (e.label) {
        std::string const& value = value_text;
        if (!value.empty()) {
            ImVec2 const value_size = calcTextSizeAt(value.c_str(), metrics.value_font_px);
            float const caption_row_bottom = rect.y - metrics.caption_gap_px;
            ImVec2 value_pos(rect.x + rect.w - value_size.x, caption_row_bottom - value_size.y);
            if (!e.horizontal && dash_markers.empty()) {
                value_pos = ImVec2(rect.x + rect.w - value_size.x - metrics.value_inset_px,
                                   rect.y + rect.h - value_size.y - metrics.value_inset_px);
            } else if (!e.horizontal) {
                value_pos = ImVec2(rect.x + (rect.w - value_size.x) / 2.0f,
                                   rect.y + rect.h + metrics.caption_gap_px);
            }
            addTextWithHalo(draw_list, value_pos, IM_COL32(255, 255, 255, 255), value.c_str(),
                            metrics.value_font_px);
        }
    }
    // The speed bar's unit caption, drawn directly BELOW the bar, LEFT-aligned at rect.x in the
    // same caption font/gap as the name above it -- empty for every stat but speed, so this is a
    // no-op for every other bar. As with the name caption above, this only centres a caption wider
    // than the bar (e.g. "km/h" over the narrow 28px speed bar), which would otherwise overhang
    // past the bar's right edge into a neighbouring element regardless of alignment.
    if (e.label) {
        std::string const unit_caption = render::hudBarUnitCaption(e.stat, hud_state.speed_unit);
        if (!unit_caption.empty()) {
            ImVec2 const caption_size =
                calcTextSizeAt(unit_caption.c_str(), metrics.caption_font_px);
            float const caption_x =
                caption_size.x > rect.w ? rect.x + (rect.w - caption_size.x) / 2.0f : rect.x;
            ImVec2 const caption_pos(caption_x, rect.y + rect.h + metrics.caption_gap_px);
            addTextAt(draw_list, caption_pos, IM_COL32(255, 255, 255, 255), unit_caption.c_str(),
                      metrics.caption_font_px);
        }
    }
}

void drawPanelElement(HudState const& hud_state, ColorPalette const& palette,
                      render::HudRect const& rect, render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    if (e.bg.a != 0) draw_list->AddRectFilled(box_min, box_max, bgColorU32(hud_state, palette, e));
    if (e.border_px > 0.0f) {
        draw_list->AddRect(box_min, box_max, borderColorU32(hud_state, palette, e), 0.0f, 0,
                           e.border_px);
    }
}

/// \brief Draws one weapons row's key cap: a rounded-rectangle key-cap background, inset from the
///   reserved key column's edges and centred vertically across the row's full height (bar + name
///   together, not just the name's own line), with `key_label` centred inside it. No-op when
///   `key_label` is empty -- an unbound row's key column stays reserved but blank.
/// \detail `lit` draws the cap pressed: the fill is `render::k_keycap_glow_fill` and the label is
///   near-black whatever `text_color` is; the border is the same either way. Unlit, the cap draws
///   in its dark fill with `text_color`. The cap's inset, height, rounding and font are multiplied
///   by `scale` (HudRowMetrics::scale), the font never below render::k_hud_row_min_text_px.
/// \pre `draw_list` non-null; `row_h > 0`; `scale > 0`.
void drawWeaponKeyCap(ImDrawList* draw_list, ImVec2 row_top_left, float column_w, float row_h,
                      float scale, ImU32 text_color, std::string_view key_label, bool lit) {
    if (key_label.empty()) return;
    float const cap_inset_px = 4.0f * scale;
    float const cap_h_px = 20.0f * scale;
    float const cap_rounding_px = 4.0f * scale;
    float const cap_font_px = std::max(render::k_hud_row_min_text_px, 12.0f * scale);
    ImVec2 const cap_min(row_top_left.x + cap_inset_px, row_top_left.y + (row_h - cap_h_px) * 0.5f);
    ImVec2 const cap_max(row_top_left.x + column_w - cap_inset_px, cap_min.y + cap_h_px);
    ImU32 const fill = lit ? ImGui::ColorConvertFloat4ToU32(render::k_keycap_glow_fill)
                           : IM_COL32(40, 40, 40, 200);
    draw_list->AddRectFilled(cap_min, cap_max, fill, cap_rounding_px);
    draw_list->AddRect(cap_min, cap_max, IM_COL32(200, 200, 200, 255), cap_rounding_px);
    char key_text[16];
    std::snprintf(key_text, sizeof(key_text), "%.*s", static_cast<int>(key_label.size()),
                  key_label.data());
    ImVec2 const text_size = calcTextSizeAt(key_text, cap_font_px);
    ImVec2 const text_pos((cap_min.x + cap_max.x - text_size.x) * 0.5f,
                          (cap_min.y + cap_max.y - text_size.y) * 0.5f);
    addTextAt(draw_list, text_pos, lit ? IM_COL32(10, 10, 10, 255) : text_color, key_text,
              cap_font_px);
}

// Every weapons row the current snapshot occupies (weapon slots not `k_none`, minus the melee
// slot while `hide_melee_slot` hides it), plus the fixed arm row (skipped while `hide_arm_slot`
// hides it) -- the single source of truth drawWeaponsElement's own row stack and
// the weapons backdrop panel's height both read, so they always agree on how many rows
// are on screen. `has_player_state == false` reads as 1 (or 0 with `hide_arm_slot`) rather than
// crashing on a stale snapshot.
std::size_t weaponsRowCount(HudState const& hud_state) {
    std::size_t const arm_row = hud_state.hide_arm_slot ? 0 : 1;
    if (!hud_state.has_player_state) return arm_row;
    PlayerState const& snap = hud_state.snapshot;
    std::size_t occupied_count = 0;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (hud_state.hide_melee_slot && i == static_cast<std::size_t>(InventorySlot::k_melee)) {
            continue;
        }
        // The arm slot never gets its own occupied-slot row here -- it draws as the fixed arm row
        // below, whatever it holds (grenade/protector/weapon/grapple).
        if (i == static_cast<std::size_t>(InventorySlot::k_arm)) continue;
        if (snap.spawn.loadout.weapons[i] != weapon::WeaponType::k_none) ++occupied_count;
    }
    return occupied_count + arm_row;
}

// ISSUE 26-10-29-14 Weapon panel empty band; Energy bar tick past its end
// ISSUE 26-12-07-16 weapon list labels are unreadable over the first-person weapon
// ISSUE 26-12-13-08 the arm (F) row draws its label dim when lit and stays unlit while a flag is
// carried
void drawWeaponsElement(HudState const& hud_state, render::HudRect const& rect,
                        render::HudElement const& e) {
    if (!hud_state.has_player_state) return;
    PlayerState const& snap = hud_state.snapshot;
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    render::HudRowMetrics const metrics = render::hudRowMetrics(rowFontPx(e));

    std::array<std::uint8_t, k_inventory_slot_count> occupied_slots{};
    std::size_t occupied_count = 0;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (hud_state.hide_melee_slot && i == static_cast<std::size_t>(InventorySlot::k_melee)) {
            continue;
        }
        if (i == static_cast<std::size_t>(InventorySlot::k_arm)) continue;
        if (snap.spawn.loadout.weapons[i] != weapon::WeaponType::k_none) {
            occupied_slots[occupied_count++] = static_cast<std::uint8_t>(i);
        }
    }
    // Every occupied slot, plus the fixed arm row (skipped while `hide_arm_slot` hides it) --
    // weaponsRowCount(hud_state) recomputes the identical count; asserting the two never drift is
    // cheap insurance since the two loops must stay in lockstep by hand.
    std::size_t const row_count = weaponsRowCount(hud_state);
    assert(row_count == occupied_count + (hud_state.hide_arm_slot ? 0 : 1));
    // Fixed pitch at the element's `font=` (render/hud_row_scale.hpp), never squeezed to fit
    // `rect.h`: a heavy suit's extra slots grow the stack upward past the box's configured top
    // instead of shrinking every row's height (squeezing would cram the caption into the previous
    // row's outline once row_count exceeded the box's own row budget, e.g. `rect.h / row_count` at
    // 160/6 = 26.7px rows).
    float const row_h = metrics.pitch_px;
    // Reserved strip left of every row's bar/name for that row's key label (a fixed column, not
    // sized per row, so every row's bar/name lines up whether or not that particular row's own key
    // happens to be bound) -- present only when `e.keys` is on; the key label itself is still
    // skipped per row when that row's `key_label` is empty (an unbound action draws no label, but
    // still leaves the column's width reserved).
    float const key_column_w = e.keys ? 30.0f * metrics.scale : 0.0f;
    // The active row's outline: its thickness, and how far it sits outside the row, sideways and
    // up/down. Up/down it keeps, thickness included, inside the free gap between two rows, so it
    // covers neither the bar above nor the name below, from about `font=9.4` up; below that the
    // text minimum leaves a gap thinner than half the line, which then lies on the row's edge.
    float const outline_px = 2.0f * metrics.scale;
    float const row_gap_px =
        row_h - metrics.caption_font_px - metrics.caption_gap_px - metrics.bar_h_px;
    ImVec2 const outline_outset(4.0f * metrics.scale, std::clamp(row_gap_px - outline_px * 0.5f,
                                                                 0.0f, 3.0f * metrics.scale));

    // `key_label` is the display name of the key that selects this row (empty = no label, either
    // because the row's own binding is unbound or the caller passed none, e.g. the arm's fallback
    // row) -- see `HudWeaponKeyLabels` (render/view_state.hpp) for where it comes from. Drawn as a
    // key cap (drawWeaponKeyCap) centred vertically across the whole row, in the reserved key
    // column, never prefixed into `name`. A name wider than the bar column (the longest weapon
    // name with the " (guided)" cue and a magazine count) is drawn at a font size scaled down to
    // the column's width, so it never runs over the key cap or past the row highlight.
    auto const draw_row = [&](std::size_t row_index, std::string_view name, bool is_active,
                              float fill_fraction, ImU32 bar_color, std::string_view key_label,
                              bool key_lit, bool overcharge_overlay = false,
                              std::span<float const> pip_fills = {},
                              std::optional<float> reload_overlay = std::nullopt,
                              std::optional<float> not_ready = std::nullopt) {
        // Anchored to the box's BOTTOM edge, counting up: row_count - 1 (the last row, the arm)
        // sits flush with the bottom regardless of how many rows precede it, so extra rows extend
        // upward past `rect.y` rather than being squeezed into `rect.h`.
        float const row_top = (rect.y + rect.h) - static_cast<float>(row_count - row_index) * row_h;
        ImU32 const text_color =
            is_active ? IM_COL32(255, 255, 255, 255) : IM_COL32(200, 200, 200, 255);
        if (e.keys) {
            drawWeaponKeyCap(draw_list, ImVec2(rect.x, row_top), key_column_w, row_h, metrics.scale,
                             text_color, key_label, key_lit);
        }
        char name_text[48];
        std::snprintf(name_text, sizeof(name_text), "%.*s", static_cast<int>(name.size()),
                      name.data());
        ImVec2 const name_size = calcTextSizeAt(name_text, metrics.caption_font_px);
        float const bar_x = rect.x + key_column_w;
        float const bar_w = rect.w - key_column_w;
        float const name_font_px = name_size.x > bar_w
                                       ? metrics.caption_font_px * bar_w / name_size.x
                                       : metrics.caption_font_px;
        float const name_w = calcTextSizeAt(name_text, name_font_px).x;
        addTextAt(draw_list, ImVec2(bar_x + bar_w - name_w, row_top), text_color, name_text,
                  name_font_px);
        ImVec2 const bar_origin(bar_x, row_top + name_size.y + metrics.caption_gap_px);
        ImVec2 const bar_end(bar_x + bar_w, bar_origin.y + metrics.bar_h_px);
        draw_list->AddRectFilled(bar_origin, bar_end, IM_COL32(40, 40, 40, 200));
        // A non-empty pip_fills (a magazine weapon, or the shotgun's fixed two-shell chamber,
        // render/weapon_pips.hpp's weaponRowPipFills) replaces the single reload bar with one pip
        // per round instead.
        if (pip_fills.empty()) {
            draw_list->AddRectFilled(
                bar_origin, ImVec2(bar_origin.x + bar_w * fill_fraction, bar_end.y), bar_color);
            if (e.box) draw_list->AddRect(bar_origin, bar_end, IM_COL32(200, 200, 200, 255));
        } else {
            drawPipRow(draw_list, bar_origin, bar_end, pip_fills, bar_color, e.box);
        }
        // A magazine row mid-reload (weaponRowReloadOverlay) draws its translucent progress bar
        // over the pips just drawn above, the same look draw_arm_row's own charge/cooldown overlay
        // uses.
        if (reload_overlay) {
            drawProgressOverlay(draw_list, bar_origin, bar_end, *reload_overlay);
        }
        if (not_ready) drawNotReadyOverlay(draw_list, bar_origin, bar_end, *not_ready);
        // Only the arm row passes `overcharge_overlay = true` (an ordinary weapon row is never
        // gated by overcharge).
        if (overcharge_overlay) {
            drawOverchargePulse(draw_list, snap, hud_state.now, bar_origin,
                                ImVec2(bar_w, bar_end.y - bar_origin.y));
        }
        if (is_active) {
            draw_list->AddRect(ImVec2(bar_origin.x - outline_outset.x, row_top - outline_outset.y),
                               ImVec2(bar_end.x + outline_outset.x, bar_end.y + outline_outset.y),
                               bar_color, 0.0f, 0, outline_px);
        }
    };

    // The arm row (draw_arm_row): a grenade, protector or grapple item
    // draws armCapacity(snap.suit_type, snap.arm_item) equal pips (k_pip_gap apart) instead of a
    // single reload bar, each filled per grenadePipFills(snap). The grapple's post-cast reload
    // (arm.cooldown_remaining / armFireCooldownNs(k_grapple)) and the railgun's cook draw a
    // translucent white overlay spanning the whole row; a charge toward the spin-up, the arm
    // slot's deploy and an arm-slot chaingun's spin-up draw the grey not-ready veil instead
    // (render::armRowReadiness), on every branch including the ordinary `draw_row` one. While the
    // deploy runs, the arm slot's cooldown holds the switch gate, not a reload: the railgun's white
    // cook overlay is not drawn and an arm-slot gun's bar is full, so the row shows the weapon's
    // colour left of the grey edge and one grey right of it. `k_weapon` with the railgun equipped
    // reuses the same pip row (its own pouch, slot_cooldown_remaining[k_arm] as the reload), with
    // the active-slot outline `draw_row` uses; `k_weapon` with any OTHER weapon (a pistol, a
    // chaingun S...) draws through `draw_row` itself, an ordinary weapon row: its pips and reload
    // overlay (weaponRowPipFills, weaponRowReloadOverlay) or, past the pip cap, its round count
    // after the name. The arm's key label draws in the same reserved key column `draw_row` uses,
    // left of the item name/bar.
    // \detail The last `crossed_count` pips (counting back from the full carry capacity) are the
    // ego's own mines currently live on the field, not being regenerated -- always 0 for a non-mine
    // loadout, since a live mine can only outlive a switch away from mines for the rest of that
    // life (see GameServer::resetAgent's own detonate-on-switch).
    // \detail A live (non-crossed-out, non-dead) pip fills in `render::armPipColor(snap.arm.item,
    // snap.spawn.arm_weapon)`: the payload colour for grenades, the railgun's and the grapple's own
    // colours for those items, the default arm-throw colour for the protector. `k_weapon` is only
    // reached here once a non-railgun weapon has already returned via the ordinary `draw_row`
    // above, so it always means the railgun.
    // \detail While `render::overchargeBlinkOn(isOvercharged(snap), now)`, `drawOverchargePulse`
    // overlays the whole row's bar (whichever branch below draws it -- pips or, for a non-railgun
    // `k_weapon` arm, the ordinary `draw_row`'s own bar via its `overcharge_overlay` argument),
    // since the arm is inert regardless of what it currently holds.
    // \detail While `isOvercharged(snap)` (the WHOLE overcharge duration, not just the blinking
    // indicator's own ON windows -- steady, so "the arm is dead" reads for the full second), every
    // pip/bar and the railgun's active-slot outline that would otherwise draw in the item's own
    // colour draw in the same dim grey a crossed-out (already-placed) mine pip uses instead -- the
    // blinking cyan `drawOverchargePulse` overlay then reads as a clear, high-contrast accent
    // against a deliberately desaturated row, rather than competing with an already-saturated item
    // colour for the same hue.
    // ISSUE 26-09-04-00 Fix arm-row and weapon pip-row HUD gaps and nits
    // ISSUE 26-09-20-07 Make overcharge HUD cues consistent (arm row, 2D border)
    auto const draw_arm_row = [&](std::size_t row_index) {
        std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
        weapon::WeaponType const arm_weapon = snap.spawn.loadout.weapons[arm_index];
        bool const arm_dead = isOvercharged(snap);
        std::optional<float> const arm_readiness = render::armRowReadiness(snap, hud_state.now);
        if (snap.live.arm.item == ArmItem::k_weapon &&
            arm_weapon != weapon::WeaponType::k_railgun) {
            std::vector<float> const pip_fills =
                render::weaponRowPipFills(snap, InventorySlot::k_arm);
            std::optional<float> const reload_overlay =
                render::weaponRowReloadOverlay(snap, InventorySlot::k_arm);
            std::string row_name = render::weaponRowName(snap, InventorySlot::k_arm);
            if (pip_fills.empty()) {
                std::string const magazine_text =
                    render::weaponRowMagazineText(snap, InventorySlot::k_arm);
                if (!magazine_text.empty()) row_name += " " + magazine_text;
            }
            bool const is_active = arm_index == snap.live.slots.current;
            std::int64_t const cooldown = toNanos(weapon::describe(arm_weapon).cooldown);
            std::int64_t const remaining = toNanos(snap.live.slots.cooldown_remaining[arm_index]);
            float const reload_fraction = arm_readiness || cooldown <= 0
                                              ? 1.0f
                                              : 1.0f - std::clamp(static_cast<float>(remaining) /
                                                                      static_cast<float>(cooldown),
                                                                  0.0f, 1.0f);
            draw_row(row_index, row_name, is_active, reload_fraction,
                     arm_dead ? k_item_unavailable_color : imColorForWeapon(arm_weapon),
                     hud_state.weapon_keys.arm, hud_state.keys.arm,
                     /*overcharge_overlay=*/true, pip_fills, reload_overlay, arm_readiness);
            return;
        }

        float const row_top = (rect.y + rect.h) - static_cast<float>(row_count - row_index) * row_h;
        if (e.keys) {
            drawWeaponKeyCap(draw_list, ImVec2(rect.x, row_top), key_column_w, row_h, metrics.scale,
                             IM_COL32(200, 200, 200, 255), hud_state.weapon_keys.arm,
                             hud_state.keys.arm);
        }
        std::string item_name;
        if (snap.live.arm.item == ArmItem::k_weapon) {
            item_name = "Railgun";
        } else if (snap.live.arm.item == ArmItem::k_grenade) {
            item_name = std::string(weapon::displayName(weapon::behavior(snap.spawn.arm_weapon))) +
                        " " +
                        capitalizedToken(weapon::name(weapon::payload(snap.spawn.arm_weapon)));
        } else {
            item_name = std::string(armItemName(snap.live.arm.item));
        }
        ImVec2 const name_size = calcTextSizeAt(item_name.c_str(), metrics.caption_font_px);
        float const bar_x = rect.x + key_column_w;
        float const bar_w = rect.w - key_column_w;
        addTextAt(draw_list, ImVec2(bar_x + bar_w - name_size.x, row_top),
                  IM_COL32(200, 200, 200, 255), item_name.c_str(), metrics.caption_font_px);
        ImVec2 const bar_origin(bar_x, row_top + name_size.y + metrics.caption_gap_px);
        ImVec2 const bar_end(bar_x + bar_w, bar_origin.y + metrics.bar_h_px);
        draw_list->AddRectFilled(bar_origin, bar_end, IM_COL32(40, 40, 40, 200));

        std::uint8_t const pip_count = armCapacity(snap.spawn.suit_type, snap.live.arm.item);
        std::array<float, 5> const fills = grenadePipFills(snap);
        std::uint8_t const crossed_count = std::min(hud_state.live_owned_placed, pip_count);
        Color const pip_rgba = render::armPipColor(snap.live.arm.item, snap.spawn.arm_weapon);
        ImU32 const pip_item_color = IM_COL32(pip_rgba.r, pip_rgba.g, pip_rgba.b, pip_rgba.a);
        if (pip_count > 0) {
            drawPipRow(
                draw_list, bar_origin, bar_end, std::span<float const>(fills.data(), pip_count),
                [&](std::uint8_t p) {
                    bool const crossed_out = p >= pip_count - crossed_count;
                    return crossed_out || arm_dead ? k_item_unavailable_color : pip_item_color;
                },
                e.box,
                [&](std::uint8_t p, ImVec2 pip_origin, ImVec2 pip_end) {
                    if (p < pip_count - crossed_count) return;
                    draw_list->AddLine(pip_origin, pip_end, IM_COL32(220, 60, 60, 255), 2.0f);
                    draw_list->AddLine(ImVec2(pip_origin.x, pip_end.y),
                                       ImVec2(pip_end.x, pip_origin.y), IM_COL32(220, 60, 60, 255),
                                       2.0f);
                });
        }
        if (snap.live.arm.item == ArmItem::k_weapon) {
            std::int64_t const cooldown =
                toNanos(weapon::describe(weapon::WeaponType::k_railgun).cooldown);
            std::int64_t const remaining = toNanos(snap.live.slots.cooldown_remaining[arm_index]);
            if (!arm_readiness && remaining > 0 && cooldown > 0) {
                float const cook_fraction =
                    1.0f - std::clamp(static_cast<float>(remaining) / static_cast<float>(cooldown),
                                      0.0f, 1.0f);
                drawProgressOverlay(draw_list, bar_origin, bar_end, cook_fraction);
            }
            if (arm_index == snap.live.slots.current) {
                draw_list->AddRect(
                    ImVec2(bar_origin.x - outline_outset.x, row_top - outline_outset.y),
                    ImVec2(bar_end.x + outline_outset.x, bar_end.y + outline_outset.y),
                    arm_dead ? k_item_unavailable_color
                             : imColorForWeapon(weapon::WeaponType::k_railgun),
                    0.0f, 0, outline_px);
            }
        } else if (snap.live.arm.item == ArmItem::k_grapple) {
            std::int64_t const cooldown = toNanos(armFireCooldownNs(ArmItem::k_grapple));
            std::int64_t const remaining = toNanos(snap.live.arm.cooldown_remaining);
            if (remaining > 0 && cooldown > 0) {
                float const cook_fraction =
                    1.0f - std::clamp(static_cast<float>(remaining) / static_cast<float>(cooldown),
                                      0.0f, 1.0f);
                drawProgressOverlay(draw_list, bar_origin, bar_end, cook_fraction);
            }
        }
        if (arm_readiness) drawNotReadyOverlay(draw_list, bar_origin, bar_end, *arm_readiness);
        // Covers the whole pip row (grenade/protector/grapple/railgun pouch), drawn last so it
        // reads over the pips/cook overlay above.
        drawOverchargePulse(draw_list, snap, hud_state.now, bar_origin,
                            ImVec2(bar_w, bar_end.y - bar_origin.y));
    };

    // The r-th (1-based) OCCUPIED non-melee slot is what `bind_weapon_slot_r` selects
    // (input/keymap.hpp through unbound/game/loadout.hpp's `nthWeaponSlot`); `weaponSlotRank` is
    // its inverse, so the key label read here is the one that selects the row.
    for (std::size_t i = 0; i < occupied_count; ++i) {
        std::uint8_t const slot = occupied_slots[i];
        weapon::WeaponType const weapon_type = snap.spawn.loadout.weapons[slot];
        bool const is_active = slot == snap.live.slots.current;
        float const reload_fraction = render::weaponRowFill(snap, static_cast<InventorySlot>(slot));
        std::string_view key_label;
        if (slot == static_cast<std::uint8_t>(InventorySlot::k_melee)) {
            key_label = hud_state.weapon_keys.melee;
        } else if (std::optional<std::uint8_t> const rank =
                       weaponSlotRank(snap.spawn.loadout.weapons, static_cast<InventorySlot>(slot));
                   rank.has_value() && *rank <= hud_state.weapon_keys.slot.size()) {
            key_label = hud_state.weapon_keys.slot[*rank - 1];
        }
        std::vector<float> const pip_fills =
            render::weaponRowPipFills(snap, static_cast<InventorySlot>(slot));
        std::optional<float> const reload_overlay =
            render::weaponRowReloadOverlay(snap, static_cast<InventorySlot>(slot));
        std::string row_name = render::weaponRowName(snap, static_cast<InventorySlot>(slot));
        if (pip_fills.empty()) {
            std::string const magazine_text =
                render::weaponRowMagazineText(snap, static_cast<InventorySlot>(slot));
            if (!magazine_text.empty()) row_name += " " + magazine_text;
        }
        // The melee row reads `imColorForMeleeBlade` (cyan for the shock baton,
        // `imColorForWeapon`'s light grey for the sword, unchanged) instead of the plain
        // `imColorForWeapon` every other row uses -- and, while that row's own weapon carries an
        // `energy_cost` the current `snap.vitals.energy` cannot cover (a swing would be ignored
        // outright, see step()'s own melee-commit gate), dims to the same
        // `k_item_unavailable_color` the arm row's own overcharge dimming uses instead of its item
        // colour.
        ImU32 bar_color = slot == static_cast<std::uint8_t>(InventorySlot::k_melee)
                              ? imColorForMeleeBlade(weapon_type)
                              : imColorForWeapon(weapon_type);
        if (slot == static_cast<std::uint8_t>(InventorySlot::k_melee)) {
            // ISSUE 26-09-03-01 Melee HUD row: look, cooldown and energy-cost cue
            weapon::Melee const& melee_spec = meleeOf(weapon_type);
            if (melee_spec.energy_cost > 0 && snap.live.vitals.energy < melee_spec.energy_cost) {
                bar_color = k_item_unavailable_color;
            }
        }
        draw_row(i, row_name, is_active, reload_fraction, bar_color, key_label,
                 /*key_lit=*/false, /*overcharge_overlay=*/false, pip_fills, reload_overlay,
                 render::weaponRowReadiness(snap, static_cast<InventorySlot>(slot)));
    }
    if (hud_state.hide_arm_slot) return;
    draw_arm_row(occupied_count);
}

void drawFpsElement(HudState const& hud_state, render::HudRect const& rect,
                    render::HudElement const& e) {
    char text[16];
    std::snprintf(text, sizeof(text), "%3.0f fps", std::clamp(hud_state.fps, 0.0, 999.0));
    // Green/white while hitting the cap; yellow once below 95% of it, red once below half -- the
    // -5% band keeps a vsync-jitter frame from flickering it. This dynamic warning color always
    // overrides the element's `color` token: the readout's whole point is the color signal.
    ImU32 color = IM_COL32(255, 255, 255, 255);
    if (hud_state.max_fps > 0.0) {
        double const frac = hud_state.fps / hud_state.max_fps;
        if (frac < 0.5) {
            color = IM_COL32(235, 60, 40, 255);
        } else if (frac < 0.95) {
            color = render::k_hud_warning_amber;
        }
    }
    addTextAt(ImGui::GetBackgroundDrawList(), ImVec2(rect.x, rect.y), color, text, e.font_px);
}

void drawPingElement(HudState const& hud_state, render::HudRect const& rect,
                     render::HudElement const& e) {
    char text[16];
    if (hud_state.ping.available) {
        double const clamped_ms = std::clamp(hud_state.ping.rtt_ms, 0.0, 999.0);
        std::snprintf(text, sizeof(text), "%3.0f ms", clamped_ms);
    } else {
        std::snprintf(text, sizeof(text), "--- ms");
    }
    addTextAt(ImGui::GetBackgroundDrawList(), ImVec2(rect.x, rect.y), colorU32(e.color), text,
              e.font_px);
}

void drawTextElement(render::HudRect const& rect, render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    if (e.bg.a != 0) {
        draw_list->AddRectFilled(ImVec2(rect.x, rect.y), ImVec2(rect.x + rect.w, rect.y + rect.h),
                                 colorU32(e.bg));
    }
    addTextAt(draw_list, ImVec2(rect.x, rect.y), colorU32(e.color), e.text.c_str(), e.font_px);
}

// ISSUE 26-09-12-00 Fix crosshair contrast, rasterisation, placement and gate test
void drawLineElement(render::HudRect const& rect, render::HudElement const& e) {
    ImGui::GetBackgroundDrawList()->AddLine(ImVec2(rect.x + e.from_x, rect.y + e.from_y),
                                            ImVec2(rect.x + e.to_x, rect.y + e.to_y),
                                            colorU32(e.color), e.thickness_px);
}

void drawCircleElement(render::HudRect const& rect, render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImVec2 const center(rect.x, rect.y);
    if (e.fill.a != 0) draw_list->AddCircleFilled(center, e.radius_px, colorU32(e.fill));
    draw_list->AddCircle(center, e.radius_px, colorU32(e.color), 0, e.border_px);
}

/// \brief Draws the resolved group of `hud_state.crosshair` at `centre =
///   render::crosshairCentre(rect, hud_state.crosshair_anchor_override)` (the mouse in the 2D
///   backend, `rect`'s anchor point otherwise), plus the hurt ring (`drawDamageRings`) centred on
///   that same point.
/// \detail A no-op with a null set. Resolves the weapon (`render::crosshairWeapon(
///   hud_state.snapshot)` when `has_player_state`, else `std::nullopt`) against
///   `resolveCrosshairGroup`, draws the hurt ring whenever `has_player_state` (also when no group
///   resolves), then, unless the group is empty, draws every enabled element of the matching
///   group, in file order, through the same text/line/circle
///   drawers an ordinary element uses -- each shape's `offset` is relative to `centre` (viewport
///   centre re-based onto `centre.x`/`centre.y`) rather than the viewport itself,
///   moved down by `hud_state.crosshair_offset_y_px` (the rings are not moved). A `line` with
///   `extend_max_range` ends at `render::crosshairShaftEnd(to_y,
///   *hud_state.crosshair_reach_drop_px, viewport_h).to_y` while that drop has a value (the
///   max-range drop, capped at `k_crosshair_reach_drop_max_fraction` of the viewport height), else
///   as authored; when the cap cut it, `crosshairShaftChevron` at the line's end in the line's own
///   colour and thickness. Then, only when a group resolved and while
///   `hud_state.crosshair_tilted`, draws
///   `render::crosshairTiltMarks(centre, crosshair_offset_y_px, crosshair_out_of_reach)` (the
///   link to `centre` and the centre tick or X) in the colour and thickness of the group's first
///   enabled `line` element, or `#EBEBEBDC` and 1.5 px when the group has none.
///   `drawDamageRings` is called with `hud_state.has_player_state`'s own snapshot (this element
///   only draws while `crosshair_hud` holds: the ego's own body, or the followed player's in a
///   first-person follow, whose snapshot `hud_state.snapshot` then is), viewport_h for sizing, and
///   `std::nullopt` for the view yaw while `hud_state.slice_view` (the 2D side view has no
///   meaningful yaw- relative bearing) instead of `hud_state.compass_yaw_rad`.
void drawCrosshairElement(HudState const& hud_state, render::HudRect const& rect, float viewport_w,
                          float viewport_h) {
    if (hud_state.crosshair == nullptr) return;
    std::optional<weapon::WeaponType> const weapon =
        hud_state.has_player_state ? std::optional{render::crosshairWeapon(hud_state.snapshot)}
                                   : std::nullopt;
    std::string const group = render::resolveCrosshairGroup(*hud_state.crosshair, weapon);
    render::HudPoint const centre =
        render::crosshairCentre(rect, hud_state.crosshair_anchor_override);
    if (hud_state.has_player_state) {
        ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
        std::optional<double> const view_yaw_rad =
            hud_state.slice_view ? std::nullopt : hud_state.compass_yaw_rad;
        drawDamageRings(draw_list, hud_state.snapshot, hud_state.snapshot_presentation,
                        hud_state.now, ImVec2(centre.x, centre.y), viewport_h, view_yaw_rad);
    }
    if (group.empty()) return;
    render::HudColor mark_color{235, 235, 235, 220};
    float mark_thickness_px = 1.5f;
    bool mark_style_found = false;
    for (render::HudElement const& c : hud_state.crosshair->elements) {
        if (!c.enabled || c.group != group) continue;
        render::HudElement shifted = c;
        bool shaft_chevron = false;
        if (shifted.type == render::HudElementType::k_line) {
            if (!mark_style_found) {
                mark_color = shifted.color;
                mark_thickness_px = shifted.thickness_px;
                mark_style_found = true;
            }
            if (shifted.extend_max_range && hud_state.crosshair_reach_drop_px.has_value()) {
                render::CrosshairShaftEnd const end = render::crosshairShaftEnd(
                    shifted.to_y, *hud_state.crosshair_reach_drop_px, viewport_h);
                shifted.to_y = end.to_y;
                shaft_chevron = end.capped;
            }
        }
        shifted.offset_x += centre.x - viewport_w / 2.0f;
        shifted.offset_y += centre.y - viewport_h / 2.0f + hud_state.crosshair_offset_y_px;
        ImVec2 const content = contentSizeFor(shifted);
        render::HudRect const shifted_rect =
            resolveHudRect(shifted, viewport_w, viewport_h, content.x, content.y);
        switch (shifted.type) {
            case render::HudElementType::k_text:
                drawTextElement(shifted_rect, shifted);
                break;
            case render::HudElementType::k_line:
                drawLineElement(shifted_rect, shifted);
                if (shaft_chevron) {
                    for (render::CrosshairSegment const& segment : render::crosshairShaftChevron(
                             {shifted_rect.x + shifted.to_x, shifted_rect.y + shifted.to_y})) {
                        ImGui::GetBackgroundDrawList()->AddLine(
                            ImVec2(segment.from.x, segment.from.y),
                            ImVec2(segment.to.x, segment.to.y), colorU32(shifted.color),
                            shifted.thickness_px);
                    }
                }
                break;
            case render::HudElementType::k_circle:
                drawCircleElement(shifted_rect, shifted);
                break;
            default:
                break;
        }
    }
    if (!hud_state.crosshair_tilted) return;
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    for (render::CrosshairSegment const& segment : render::crosshairTiltMarks(
             centre, hud_state.crosshair_offset_y_px, hud_state.crosshair_out_of_reach)) {
        draw_list->AddLine(ImVec2(segment.from.x, segment.from.y),
                           ImVec2(segment.to.x, segment.to.y), colorU32(mark_color),
                           mark_thickness_px);
    }
}

// ISSUE 26-11-10-21 Compass labels and keymap captions are about 6 px glyphs at 720p
void drawKeymapElement(render::HudRect const& rect, render::HudElement const& e,
                       HudKeyLevels const& levels, HudKeyLabels const& labels, bool slice_view) {
    render::HudKeySet const resolved_set = render::resolveKeySet(e.keyset, slice_view);
    auto const [cols, rows] = render::keymapGrid(resolved_set);
    constexpr float k_cell_gap = 2.0f;
    float const cap_px =
        std::min(rect.w / static_cast<float>(cols), rect.h / static_cast<float>(rows)) - k_cell_gap;
    std::vector<render::Keycap> const caps = render::keymapCaps(resolved_set, levels, labels);
    render::drawKeycaps(ImGui::GetBackgroundDrawList(), ImVec2(rect.x, rect.y), cap_px, k_cell_gap,
                        caps, e.keys, colorU32(e.color));
}

// A camera-independent, fixed orthographic front view (x = screen right, z = screen up, y/depth
// dropped) of the same acceleration breakdown the F3 "force widget" draws camera-relative
// (render/hud_overlays_3d.cpp's drawDebugForceWidget3d, renderer.cpp's drawDebugVectors): this
// element is a SEPARATE, backend-agnostic drawer, gated on its own `enabled` and drawn every
// gameplay_hud frame drawHudLayout runs -- unlike the F3 overlay's own runtime toggle -- not a
// replacement for that per-backend overlay, which still draws independently on its own trigger.
// The two agree on WHERE `debug_vectors` sits: drawDebugVectors3d resolves this same
// element's rect whenever F3 is on (ignoring `enabled`, which only gates THIS passive copy),
// falling back to the element's shipped default rect when the active layout carries none. Both
// can be on screen at once (this one, plus F3's) since neither gates the other.
void drawDebugVectorsElement(HudState const& hud_state, render::HudRect const& rect,
                             render::HudElement const& e) {
    if (!hud_state.has_player_state) return;
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    ImU32 const bg = e.bg.a != 0 ? colorU32(e.bg) : IM_COL32(15, 15, 20, 160);
    draw_list->AddRectFilled(box_min, box_max, bg);
    if (e.box) draw_list->AddRect(box_min, box_max, IM_COL32(90, 90, 100, 255));
    ImVec2 const center((box_min.x + box_max.x) * 0.5f, (box_min.y + box_max.y) * 0.5f);
    constexpr double k_px_per_m_per_s2 = 12.0;
    PlayerDebugInfo const& debug = hud_state.snapshot_debug;
    auto const arrow_for = [&](Vec3d const& accel, ImU32 color) {
        double const screen_dx = accel.x / 1000.0;
        double const screen_dy = -accel.z / 1000.0;
        ImVec2 const to(center.x + static_cast<float>(screen_dx * k_px_per_m_per_s2),
                        center.y + static_cast<float>(screen_dy * k_px_per_m_per_s2));
        draw_list->AddLine(center, to, color, 2.0f);
    };
    arrow_for(debug.gravity_accel, IM_COL32(255, 80, 80, 255));
    arrow_for(debug.movement_accel, IM_COL32(255, 180, 60, 255));
    arrow_for(debug.air_drag_accel, IM_COL32(100, 160, 255, 255));
    arrow_for(debug.thrust_accel, IM_COL32(80, 255, 120, 255));
    arrow_for(debug.net_accel, IM_COL32(255, 255, 255, 255));
}

ImU32 colorU32FromSDL(SDL_FColor const& c, float alpha) {
    return IM_COL32(static_cast<int>(c.r * 255.0f + 0.5f), static_cast<int>(c.g * 255.0f + 0.5f),
                    static_cast<int>(c.b * 255.0f + 0.5f), static_cast<int>(alpha * 255.0f + 0.5f));
}

ImU32 terrainCellColorU32(std::uint8_t shade) {
    float const t = static_cast<float>(shade) / 255.0f;
    float const grey =
        static_cast<float>(k_overview_shade_floor) + static_cast<float>(k_overview_shade_span) * t;
    int const r = static_cast<int>(grey);
    int const g = r;
    int const b = static_cast<int>(grey * 0.9f);
    return IM_COL32(r, g, b, 255);
}

/// \brief The index range along one axis (of `count` equal cells spanning `[-half, half]` mm)
///   that can overlap the view window `[view.center - half_view, view.center + half_view]` mm.
/// \detail `[begin, end)`, both clamped to `[0, count]`; used to skip cells the range-mode minimap
///   cannot show at all rather than submitting all `count` of them and relying on the ImGui clip
///   rect to discard the rest. In whole-map mode the view spans the whole map, so this covers
///   every cell same as before -- the skip only changes anything once the map exceeds the view.
std::pair<std::uint32_t, std::uint32_t> visibleCellRange(double center_mm, double half_view_mm,
                                                         double half_extent_mm, double cell_mm,
                                                         std::uint32_t count) {
    double const min_mm = center_mm - half_view_mm;
    double const max_mm = center_mm + half_view_mm;
    double const begin_raw = (min_mm + half_extent_mm) / cell_mm;
    double const end_raw = std::ceil((max_mm + half_extent_mm) / cell_mm);
    auto const clamp_index = [count](double raw) -> std::uint32_t {
        if (raw <= 0.0) return 0;
        if (raw >= static_cast<double>(count)) return count;
        return static_cast<std::uint32_t>(raw);
    };
    return {clamp_index(begin_raw), clamp_index(end_raw)};
}

/// \brief Draws `terrain`'s cells visible through `view` as opaque rects.
/// \detail With `view.rotation_rad != 0` each cell is its four world corners through
///   render::overviewToScreen, filled as a convex quad with ImDrawListFlags_AntiAliasedFill
///   cleared (the same seam reason as below), and the visible cell range uses the rect's
///   half-diagonal on both axes. Otherwise, when `round` is set, a cell not wholly inside `field`'s
///   outline (render::minimapCellInsideField) is clipped to `outline` (render::clipConvexPolygon)
///   and drawn as a convex polygon, and skipped when nothing of it is left; otherwise every cell is
///   a rect. The clipped polygons are filled with ImDrawListFlags_AntiAliasedFill cleared: ImGui's
///   fill fringe ramps alpha across every polygon edge, which would leave half-transparent seams
///   where a clipped cell meets its neighbours; the caller's round border covers the hard outer
///   edge.
void drawMinimapTerrain(ImDrawList* draw_list, render::OverviewView const& view,
                        OverviewTerrain const& terrain, PlayBoundsMm const& field, bool round,
                        std::span<render::OverviewScreenPoint const> outline) {
    double const cell_w = static_cast<double>(terrain.map_width_mm) / terrain.cols;
    double const cell_h = static_cast<double>(terrain.map_depth_mm) / terrain.rows;
    double const half_w = static_cast<double>(terrain.map_width_mm) / 2.0;
    double const half_h = static_cast<double>(terrain.map_depth_mm) / 2.0;
    bool const rotated = view.rotation_rad != 0.0;
    double const half_diagonal_px =
        std::hypot(static_cast<double>(view.width), static_cast<double>(view.height)) / 2.0;
    double const half_view_w_px =
        rotated ? half_diagonal_px : static_cast<double>(view.width) / 2.0;
    double const half_view_h_px =
        rotated ? half_diagonal_px : static_cast<double>(view.height) / 2.0;
    double const half_view_w_mm =
        view.pixels_per_mm > 0.0 ? half_view_w_px / view.pixels_per_mm : half_w;
    double const half_view_h_mm =
        view.pixels_per_mm > 0.0 ? half_view_h_px / view.pixels_per_mm : half_h;
    auto const [col_begin, col_end] =
        visibleCellRange(view.center_x_mm, half_view_w_mm, half_w, cell_w, terrain.cols);
    auto const [row_begin, row_end] =
        visibleCellRange(view.center_y_mm, half_view_h_mm, half_h, cell_h, terrain.rows);
    for (std::uint32_t row = row_begin; row < row_end; ++row) {
        double const y0 = -half_h + static_cast<double>(row) * cell_h;
        for (std::uint32_t col = col_begin; col < col_end; ++col) {
            double const x0 = -half_w + static_cast<double>(col) * cell_w;
            ImU32 const color = terrainCellColorU32(terrain.at(col, row));
            if (rotated) {
                std::array<render::OverviewScreenPoint, 4> const quad{
                    render::overviewToScreen(view, x0, y0 + cell_h),
                    render::overviewToScreen(view, x0 + cell_w, y0 + cell_h),
                    render::overviewToScreen(view, x0 + cell_w, y0),
                    render::overviewToScreen(view, x0, y0)};
                std::array<ImVec2, 4> points{};
                for (std::size_t i = 0; i < quad.size(); ++i) {
                    points[i] = ImVec2(quad[i].x, quad[i].y);
                }
                ImDrawListFlags const saved_flags = draw_list->Flags;
                draw_list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
                draw_list->AddConvexPolyFilled(points.data(), static_cast<int>(points.size()),
                                               color);
                draw_list->Flags = saved_flags;
                continue;
            }
            render::OverviewScreenPoint const p0 = render::overviewToScreen(view, x0, y0);
            render::OverviewScreenPoint const p1 =
                render::overviewToScreen(view, x0 + cell_w, y0 + cell_h);
            if (!round || render::minimapCellInsideField(field, x0, y0, x0 + cell_w, y0 + cell_h)) {
                draw_list->AddRectFilled(ImVec2(p0.x, p0.y), ImVec2(p1.x, p1.y), color);
                continue;
            }
            std::array<render::OverviewScreenPoint, 4> const cell{
                render::OverviewScreenPoint{p0.x, p1.y}, render::OverviewScreenPoint{p1.x, p1.y},
                render::OverviewScreenPoint{p1.x, p0.y}, render::OverviewScreenPoint{p0.x, p0.y}};
            std::vector<render::OverviewScreenPoint> const clipped =
                render::clipConvexPolygon(cell, outline);
            if (clipped.empty()) continue;
            std::vector<ImVec2> points;
            points.reserve(clipped.size());
            for (render::OverviewScreenPoint const& p : clipped) points.emplace_back(p.x, p.y);
            ImDrawListFlags const saved_flags = draw_list->Flags;
            draw_list->Flags &= ~ImDrawListFlags_AntiAliasedFill;
            draw_list->AddConvexPolyFilled(points.data(), static_cast<int>(points.size()), color);
            draw_list->Flags = saved_flags;
        }
    }
}

/// \brief White at `alpha` in [0, 1] as an ImU32.
ImU32 whiteAt(float alpha) {
    return IM_COL32(255, 255, 255, static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
}

/// \brief Black at `alpha` in [0, 1] as an ImU32.
ImU32 blackAt(float alpha) {
    return IM_COL32(0, 0, 0, static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
}

/// \brief Draws the viewer's FOV on the minimap around `center`: the dark wedge between `rays`
///   then the two white rays, `thickness` px wide, each over a black halo.
/// \detail The span from the rays' inner to outer end is split into `render::k_fov_bands` equal
///   bands. Each band of the wedge is a black quad between the two rays whose inner and outer
///   vertices carry `render::minimapFovAlpha(f).fill` at their own radius fraction `f`, so the
///   shade fades smoothly from the ego outward (a dark tint survives light and patterned terrain;
///   a white one did not). Each ray band is a white segment at the `.ray` alpha of its midpoint,
///   drawn over a black segment `thickness + 2` px wide at `.ray * k_fov_ray_halo_factor`. The
///   wedge is drawn first, then every halo, then the rays.
void drawMinimapFovWedge(ImDrawList* draw_list, ImVec2 center,
                         std::array<render::MinimapFovRay, 2> const& rays, float thickness) {
    auto const at = [&](render::MinimapFovRay const& ray, float t) {
        return ImVec2(center.x + ray.from.x + (ray.to.x - ray.from.x) * t,
                      center.y + ray.from.y + (ray.to.y - ray.from.y) * t);
    };
    ImVec2 const uv = ImGui::GetFontTexUvWhitePixel();
    float const band = 1.0f / static_cast<float>(render::k_fov_bands);
    for (int i = 0; i < render::k_fov_bands; ++i) {
        float const t0 = static_cast<float>(i) * band;
        float const t1 = t0 + band;
        ImU32 const near_color = blackAt(render::minimapFovAlpha(t0).fill);
        ImU32 const far_color = blackAt(render::minimapFovAlpha(t1).fill);
        draw_list->PrimReserve(6, 4);
        ImDrawIdx const base = static_cast<ImDrawIdx>(draw_list->_VtxCurrentIdx);
        draw_list->PrimWriteVtx(at(rays[0], t0), uv, near_color);
        draw_list->PrimWriteVtx(at(rays[1], t0), uv, near_color);
        draw_list->PrimWriteVtx(at(rays[1], t1), uv, far_color);
        draw_list->PrimWriteVtx(at(rays[0], t1), uv, far_color);
        draw_list->PrimWriteIdx(base);
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1));
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 2));
        draw_list->PrimWriteIdx(base);
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 2));
        draw_list->PrimWriteIdx(static_cast<ImDrawIdx>(base + 3));
    }
    for (bool const halo : {true, false}) {
        for (render::MinimapFovRay const& ray : rays) {
            for (int i = 0; i < render::k_fov_bands; ++i) {
                float const t0 = static_cast<float>(i) * band;
                float const t1 = t0 + band;
                float const alpha = render::minimapFovAlpha(0.5f * (t0 + t1)).ray;
                if (halo) {
                    draw_list->AddLine(at(ray, t0), at(ray, t1),
                                       blackAt(alpha * render::k_fov_ray_halo_factor),
                                       thickness + 2.0f);
                } else {
                    draw_list->AddLine(at(ray, t0), at(ray, t1), whiteAt(alpha), thickness);
                }
            }
        }
    }
}

/// \brief Which part of a minimap agent drawMinimapAgent draws.
enum class MinimapAgentLayer : std::uint8_t { k_fov_wedge, k_symbol };

/// \brief Draws one agent on the HUD minimap through `drawOverviewAgentSymbol`, its symbol's
///   forward the agent's `render::minimapHeadingDirection` (the yaw override only for the viewer)
///   through `render::overviewDirectionToScreen`.
/// \detail For the viewer row with both `viewer_heading_yaw` and `viewer_fov_deg` set and a
///   non-zero heading, the facing is drawn as the two edges of the live horizontal FOV
///   (`render::minimapFovRays`, the FOV clamped to [1, 179] degrees) over a faint dark wedge
///   (`drawMinimapFovWedge`, fading outward), white on a black halo, `1.5 * scale` thick, each
///   starting just outside the viewer ring's line and running
///   `render::k_overview_fov_ray_length_factor * radius` further out; the symbol, drawn after, gets
///   no centre tick. Otherwise the viewer gets the single heading tick of
///   `render::k_overview_heading_tick_factor * radius` from `render::minimapHeadingDirection`, and
///   a non-viewer gets no tick. Both the rays and the tick turn with `view`'s rotation
///   (render::overviewDirectionToScreen). `layer` picks the part drawn: `k_fov_wedge` only the
///   viewer's FOV wedge and rays (nothing otherwise), `k_symbol` only the symbol and its tick, so
///   the caller can draw every other agent's symbol between the two. A set `symbol_color` replaces
///   the team's effect colour as the symbol's fill (or sparse ring) colour.
void drawMinimapAgent(ImDrawList* draw_list, ColorPalette const& palette,
                      render::OverviewView const& view, OverviewAgent const& agent, float scale,
                      std::optional<double> viewer_heading_yaw,
                      std::optional<double> viewer_fov_deg, MinimapAgentLayer layer,
                      std::optional<Color> symbol_color) {
    render::OverviewScreenPoint const center =
        render::overviewToScreen(view, agent.x_mm, agent.y_mm);
    float const radius = render::overviewAgentRadiusPx(agent.suit, view, ImGui::GetFontSize());
    float heading_dx = 0.0f;
    float heading_dy = 0.0f;
    auto const [heading_x, heading_y] =
        render::minimapHeadingDirection(agent, agent.is_viewer ? viewer_heading_yaw : std::nullopt);
    render::OverviewScreenPoint const screen_heading =
        render::overviewDirectionToScreen(view, heading_x, heading_y);
    if (agent.is_viewer) {
        bool const has_heading = heading_x != 0.0 || heading_y != 0.0;
        if (has_heading && viewer_heading_yaw.has_value() && viewer_fov_deg.has_value()) {
            float const inner = radius + 1.5f * scale + render::k_overview_viewer_ring_px * scale;
            float const outer = inner + render::k_overview_fov_ray_length_factor * radius;
            double const fov = std::clamp(*viewer_fov_deg, 1.0, 179.0);
            if (layer == MinimapAgentLayer::k_fov_wedge) {
                drawMinimapFovWedge(
                    draw_list, ImVec2(center.x, center.y),
                    render::minimapFovRays(screen_heading.x, -screen_heading.y, fov, inner, outer),
                    1.5f * scale);
            }
        } else if (has_heading) {
            float const len = render::k_overview_heading_tick_factor * radius;
            heading_dx = screen_heading.x * len;
            heading_dy = screen_heading.y * len;
        }
    }
    if (layer != MinimapAgentLayer::k_symbol) return;
    drawOverviewAgentSymbol(draw_list, ImVec2(center.x, center.y), radius, scale, agent.suit,
                            symbol_color.value_or(paletteTeam(palette, agent.team_id).effect),
                            agent.is_viewer, heading_dx, heading_dy, screen_heading.x,
                            screen_heading.y, agent.sparse);
}

/// \brief A structure footprint already clipped to a round minimap (`points`, a convex polygon
///   in screen pixels): filled in `fill`, outlined closed in `rim` at
///   `k_overview_structure_outline_px * scale`, like drawOverviewStructureSymbol.
void drawClippedStructureSymbol(ImDrawList* draw_list, std::span<ImVec2 const> points,
                                LayerRgba fill, LayerRgba rim, float scale) {
    ImU32 const fill_col = colorU32FromSDL(SDL_FColor{fill.r, fill.g, fill.b, fill.a}, fill.a);
    ImU32 const rim_col = colorU32FromSDL(SDL_FColor{rim.r, rim.g, rim.b, rim.a}, rim.a);
    draw_list->AddConvexPolyFilled(points.data(), static_cast<int>(points.size()), fill_col);
    draw_list->AddPolyline(points.data(), static_cast<int>(points.size()), rim_col,
                           ImDrawFlags_Closed, render::k_overview_structure_outline_px * scale);
}

// ISSUE 26-09-05-02 Fix minimap terrain, aspect, structure contrast and heading
void drawMinimapElement(HudState const& hud_state, ColorPalette const& palette,
                        render::HudRect const& configured_rect, render::HudElement const& e,
                        float viewport_w, float viewport_h) {
    if (!hud_state.world_hud || hud_state.overview == nullptr) return;
    OverviewFrame const& frame = *hud_state.overview;
    PlayBoundsMm const field =
        render::minimapField(hud_state.play_field, frame.map_width_mm, frame.map_depth_mm);
    OverviewAgent const* viewer = nullptr;
    for (OverviewAgent const& agent : frame.agents) {
        if (agent.is_viewer) {
            viewer = &agent;
            break;
        }
    }
    std::optional<render::MinimapViewer> minimap_viewer;
    if (viewer != nullptr) {
        minimap_viewer = render::MinimapViewer{static_cast<double>(viewer->x_mm),
                                               static_cast<double>(viewer->y_mm),
                                               hud_state.viewer_heading_yaw_override};
    }
    render::MinimapFrame const minimap_frame =
        render::minimapFrame(e, viewport_w, viewport_h, field, minimap_viewer);
    render::HudRect const& rect = minimap_frame.rect;
    render::OverviewView const& view = minimap_frame.view;
    bool const round = minimap_frame.round;
    render::OverviewView configured_view;
    configured_view.width = configured_rect.w;
    configured_view.height = configured_rect.h;
    float const scale = render::overviewSymbolScale(configured_view);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    draw_list->PushClipRect(box_min, box_max, true);
    std::vector<render::OverviewScreenPoint> const outline =
        render::minimapFieldOutline(view, field);
    std::vector<ImVec2> outline_points;
    outline_points.reserve(outline.size());
    for (render::OverviewScreenPoint const& p : outline) outline_points.emplace_back(p.x, p.y);
    int const outline_count = static_cast<int>(outline_points.size());

    if (e.bg.a != 0) {
        if (round) {
            draw_list->AddConvexPolyFilled(outline_points.data(), outline_count,
                                           bgColorU32(hud_state, palette, e));
        } else {
            draw_list->AddRectFilled(box_min, box_max, bgColorU32(hud_state, palette, e));
        }
    }

    if (e.terrain && hud_state.overview_terrain != nullptr) {
        drawMinimapTerrain(draw_list, view, *hud_state.overview_terrain, field, round, outline);
    }

    if (e.terrain && hud_state.overview_structures != nullptr) {
        for (OverviewStructure const& structure : *hud_state.overview_structures) {
            if (round) {
                double cx = 0.0;
                double cy = 0.0;
                for (auto const& corner : structure.corners) {
                    cx += corner.x_mm / static_cast<double>(structure.corners.size());
                    cy += corner.y_mm / static_cast<double>(structure.corners.size());
                }
                if (!boundsContain(field, cx, cy)) continue;
            }
            std::array<ImVec2, 4> corners{};
            std::array<render::OverviewScreenPoint, 4> screen_corners{};
            for (std::size_t i = 0; i < corners.size(); ++i) {
                screen_corners[i] = render::overviewToScreen(view, structure.corners[i].x_mm,
                                                             structure.corners[i].y_mm);
                corners[i] = ImVec2(screen_corners[i].x, screen_corners[i].y);
            }
            if (!round) {
                drawOverviewStructureSymbol(draw_list, corners, structure.fill, structure.rim,
                                            scale);
                continue;
            }
            std::vector<render::OverviewScreenPoint> const clipped =
                render::clipConvexPolygon(screen_corners, outline);
            if (clipped.empty()) continue;
            std::vector<ImVec2> points;
            points.reserve(clipped.size());
            for (render::OverviewScreenPoint const& p : clipped) points.emplace_back(p.x, p.y);
            drawClippedStructureSymbol(draw_list, points, structure.fill, structure.rim, scale);
        }
    }

    draw_list->AddPolyline(outline_points.data(), outline_count, colorU32(e.color),
                           ImDrawFlags_Closed, 1.0f);

    if (e.shots) {
        for (OverviewBlast const& blast : frame.blasts) {
            std::int64_t const age_ns = std::max<std::int64_t>(blast.age_ns, 0);
            if (age_ns >= k_explosion_visual_lifetime_ns) continue;
            if (round && !boundsContain(field, blast.x_mm, blast.y_mm)) continue;
            float const alpha = 1.0f - static_cast<float>(age_ns) /
                                           static_cast<float>(k_explosion_visual_lifetime_ns);
            render::OverviewScreenPoint const p =
                render::overviewToScreen(view, blast.x_mm, blast.y_mm);
            float const radius_px =
                std::max(static_cast<float>(blast.radius_mm * view.pixels_per_mm),
                         render::k_overview_blast_min_radius_px * scale);
            drawOverviewBlastSymbol(draw_list, ImVec2(p.x, p.y), radius_px, blast.kind, alpha);
        }

        for (OverviewBeam const& beam : frame.beams) {
            float const alpha = beamTrailAlpha(beam.kind, beam.age_ns);
            if (alpha <= 0.0f) continue;
            render::OverviewScreenPoint a =
                render::overviewToScreen(view, beam.start_x_mm, beam.start_y_mm);
            render::OverviewScreenPoint b =
                render::overviewToScreen(view, beam.end_x_mm, beam.end_y_mm);
            if (round) {
                std::optional<render::OverviewScreenSegment> const clipped =
                    render::clipSegmentToConvexPolygon(a, b, outline);
                if (!clipped.has_value()) continue;
                a = clipped->a;
                b = clipped->b;
            }
            ImU32 const color = colorU32FromSDL(
                roundKindColor(palette, beam.owner, beam.owner_team, beam.kind), alpha);
            draw_list->AddLine(ImVec2(a.x, a.y), ImVec2(b.x, b.y), color,
                               render::k_overview_beam_width_px * scale);
        }

        for (OverviewShot const& shot : frame.shots) {
            if (isBeamTrailProjectile(shot.kind)) continue;
            if (round && !boundsContain(field, shot.x_mm, shot.y_mm)) continue;
            render::OverviewScreenPoint const p =
                render::overviewToScreen(view, shot.x_mm, shot.y_mm);
            drawOverviewShotSymbol(
                draw_list, ImVec2(p.x, p.y), render::k_overview_shot_radius_px * scale,
                colorU32FromSDL(roundKindColor(palette, shot.owner, shot.owner_team, shot.kind),
                                1.0f));
        }
    }

    // Every stand's contour first, then every flag's filled pennant -- at home the two coincide
    // and the filled pennant covers the contour.
    for (OverviewFlag const& flag : frame.flags) {
        render::OverviewScreenPoint const base =
            render::overviewToScreen(view, flag.stand_x_mm, flag.stand_y_mm);
        drawOverviewFlagSymbol(draw_list, ImVec2(base.x, base.y),
                               render::k_overview_flag_height_px * scale, scale,
                               paletteTeam(palette, flag.team_id).effect, /*filled=*/false);
    }
    for (OverviewFlag const& flag : frame.flags) {
        render::OverviewScreenPoint const base =
            render::overviewToScreen(view, flag.x_mm, flag.y_mm);
        drawOverviewFlagSymbol(draw_list, ImVec2(base.x, base.y),
                               render::k_overview_flag_height_px * scale, scale,
                               paletteTeam(palette, flag.team_id).effect, /*filled=*/true);
    }

    std::unordered_map<std::uint64_t, HudSpotPing const*> active_pings;
    for (HudSpotPing const& ping : hud_state.spot_pings) {
        if (!render::spotPingActive(ping.age_ns)) continue;
        auto [it, inserted] = active_pings.try_emplace(ping.target, &ping);
        if (!inserted && ping.age_ns < it->second->age_ns) it->second = &ping;
    }
    auto const pulse_color = [&](OverviewAgent const& agent) -> std::optional<Color> {
        auto const it = active_pings.find(agent.agent_id);
        if (it == active_pings.end() || !render::spotPingPulseOn(it->second->age_ns)) {
            return std::nullopt;
        }
        return it->second->color;
    };

    if (viewer != nullptr) {
        drawMinimapAgent(draw_list, palette, view, *viewer, scale,
                         hud_state.viewer_heading_yaw_override, hud_state.viewer_fov_deg,
                         MinimapAgentLayer::k_fov_wedge, std::nullopt);
    }
    for (OverviewAgent const& agent : frame.agents) {
        auto const it = active_pings.find(agent.agent_id);
        if (it == active_pings.end()) continue;
        if (round && !boundsContain(field, agent.x_mm, agent.y_mm)) continue;
        HudSpotPing const& ping = *it->second;
        render::OverviewScreenPoint const p =
            render::overviewToScreen(view, agent.x_mm, agent.y_mm);
        float const radius = render::spotPingRadiusPx(
            ping.age_ns, view.pixels_per_mm,
            render::overviewAgentRadiusPx(agent.suit, view, ImGui::GetFontSize()));
        draw_list->AddCircle(ImVec2(p.x, p.y), radius,
                             IM_COL32(ping.color.r, ping.color.g, ping.color.b, ping.color.a), 0,
                             1.5f * scale);
    }
    for (OverviewAgent const& agent : frame.agents) {
        if (agent.is_viewer) continue;
        drawMinimapAgent(draw_list, palette, view, agent, scale, std::nullopt, std::nullopt,
                         MinimapAgentLayer::k_symbol, pulse_color(agent));
    }
    if (viewer != nullptr) {
        drawMinimapAgent(draw_list, palette, view, *viewer, scale,
                         hud_state.viewer_heading_yaw_override, hud_state.viewer_fov_deg,
                         MinimapAgentLayer::k_symbol, pulse_color(*viewer));
    }

    draw_list->PopClipRect();
    if (e.border_px > 0.0f) {
        if (round) {
            draw_list->AddPolyline(outline_points.data(), outline_count,
                                   borderColorU32(hud_state, palette, e), ImDrawFlags_Closed,
                                   e.border_px);
        } else {
            draw_list->AddRect(box_min, box_max, borderColorU32(hud_state, palette, e), 0.0f, 0,
                               e.border_px);
        }
    }
}

// -- score / compass / announce -------------------------------------------------

/// \brief The centre column's second row: render/score_clock.hpp's scorePhaseText over `match`.
std::string scorePhaseText(MatchHudView const& match) {
    return scorePhaseText(ScorePhase{match.phase_name, match.phase_remaining_s, match.round_based,
                                     match.round_index, match.overtime});
}

void drawCenteredText(ImDrawList* draw_list, float center_x, float y, float font_px, ImU32 color,
                      std::string const& text) {
    ImVec2 const size = calcTextSizeAt(text.c_str(), font_px);
    addTextWithHalo(draw_list, ImVec2(center_x - size.x * 0.5f, y), color, text.c_str(), font_px);
}

/// \brief One segment's resolved draw colour: its own `color` (a player's roster/team colour,
///   its bytes exactly) if set, else `tone_color` -- both at `alpha`.
ImU32 segmentColorU32(HudTextSegment const& segment, SDL_FColor const& tone_color, float alpha) {
    if (segment.color) {
        return colorU32FromPalette(Color{segment.color->r, segment.color->g, segment.color->b, 255},
                                   alpha);
    }
    return colorU32FromSDL(tone_color, alpha);
}

/// \brief On-screen width of one segment at `font_px`: render::feedGlyphWidth for a glyph segment,
///   its text's width otherwise.
float segmentWidth(HudTextSegment const& segment, float font_px) {
    if (segment.glyph != render::FeedGlyph::k_none) {
        return render::feedGlyphWidth(segment.glyph, font_px);
    }
    return calcTextSizeAt(segment.text.c_str(), font_px).x;
}

/// \brief Total on-screen width of `segments`, concatenated, at `font_px` (text segments by their
///   text, glyph segments by render::feedGlyphWidth) -- what a centred line (drawAnnounceElement)
///   or a right-aligned one (drawEventLogElement) needs before it can place its first segment.
float segmentsWidth(std::vector<HudTextSegment> const& segments, float font_px) {
    float width = 0.0f;
    for (HudTextSegment const& segment : segments) {
        width += segmentWidth(segment, font_px);
    }
    return width;
}

/// \brief Draws feed glyph `glyph` in the box `font_px` high from `(x, y)`, as wide as
///   render::feedGlyphWidth(glyph, font_px), in `color`.
/// \detail Shaft: a 1.5 px line across the whole width at mid-height. Head: the same line up to
///   half a font short of the right edge, then a filled right-pointing triangle half a font long
///   and half a font high, its tip at the right edge. Skull: drawSkullSymbol `font_px` across,
///   centred half a font left of the right edge at mid-height. Flag: drawOverviewFlagSymbol,
///   filled, in `color`'s RGB with cloth, rim and pole at `color`'s alpha (the line's), pole base
///   0.8 font left of the right edge on the box's bottom, 0.9 font high. Blank and k_none: nothing.
void drawFeedGlyph(ImDrawList* draw_list, render::FeedGlyph glyph, float x, float y, float font_px,
                   ImU32 color) {
    float const w = render::feedGlyphWidth(glyph, font_px);
    float const half = font_px * 0.5f;
    float const mid_y = y + half;
    constexpr float k_line_px = 1.5f;
    switch (glyph) {
        case render::FeedGlyph::k_arrow_shaft:
            draw_list->AddLine(ImVec2(x, mid_y), ImVec2(x + w, mid_y), color, k_line_px);
            break;
        case render::FeedGlyph::k_arrow_head:
            draw_list->AddLine(ImVec2(x, mid_y), ImVec2(x + w - half, mid_y), color, k_line_px);
            draw_list->AddTriangleFilled(ImVec2(x + w - half, mid_y - half * 0.5f),
                                         ImVec2(x + w, mid_y),
                                         ImVec2(x + w - half, mid_y + half * 0.5f), color);
            break;
        case render::FeedGlyph::k_skull:
            drawSkullSymbol(draw_list, ImVec2(x + w - half, mid_y), font_px, color);
            break;
        case render::FeedGlyph::k_flag: {
            Color const rgb{static_cast<U8>((color >> IM_COL32_R_SHIFT) & 0xFFu),
                            static_cast<U8>((color >> IM_COL32_G_SHIFT) & 0xFFu),
                            static_cast<U8>((color >> IM_COL32_B_SHIFT) & 0xFFu), 255};
            float const alpha = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFFu) / 255.0f;
            drawOverviewFlagSymbol(draw_list, ImVec2(x + w - 0.8f * font_px, y + font_px),
                                   0.9f * font_px, 1.0f, rgb, true, alpha);
            break;
        }
        case render::FeedGlyph::k_blank:
        case render::FeedGlyph::k_none:
            break;
    }
}

/// \brief Draws `segments` left to right starting at `(x, y)`, each in its own colour
///   (segmentColorU32) at `alpha`, haloed by `addTextWithHalo` in the segment's `outline` colour
///   (black when it has none) -- whose own outline is always
///   fully opaque regardless of `alpha`, the same convention every other haloed HUD text here uses
///   (drawScoreElement/compass labels never scale their halo down either). A feed line that has
///   faded most of the way out still needs its dark outline at full strength to stay legible over
///   a mid-tone background (a lit structure face, a bright sky); scaling the halo down WITH the
///   glyph would collapse both together, and a low-alpha line would vanish into anything but a dark
///   background. A glyph segment (`glyph` not k_none) draws its symbol instead (drawFeedGlyph, in
///   the same colour, no halo) and advances by render::feedGlyphWidth. Returns the cursor x past
///   the last segment.
float drawTextSegments(ImDrawList* draw_list, std::vector<HudTextSegment> const& segments, float x,
                       float y, float font_px, SDL_FColor const& tone_color, float alpha) {
    float cursor_x = x;
    for (HudTextSegment const& segment : segments) {
        ImU32 const color = segmentColorU32(segment, tone_color, alpha);
        ImU32 const halo = segment.outline ? IM_COL32(segment.outline->r, segment.outline->g,
                                                      segment.outline->b, 255)
                                           : IM_COL32(0, 0, 0, 255);
        if (segment.glyph != render::FeedGlyph::k_none) {
            drawFeedGlyph(draw_list, segment.glyph, cursor_x, y, font_px, color);
        } else {
            addTextWithHalo(draw_list, ImVec2(cursor_x, y), color, segment.text.c_str(), font_px,
                            halo);
        }
        cursor_x += segmentWidth(segment, font_px);
    }
    return cursor_x;
}

/// \brief Row 2 of a score-box flag column while that flag is carried: "has the " (untinted,
///   drawn in the row's grey) then the word "flag" in team `flag_team`'s resolved effect colour
///   (white for a team that is not numbered) -- the HUD-side twin of ui::flagWordSegment, never a
///   colour word.
/// \todo ISSUE 26-12-08-21 Decide: the flag word's colour for a team that is not numbered
std::vector<HudTextSegment> scoreFlagCarriedSegments(ColorPalette const& palette,
                                                     std::uint8_t flag_team) {
    SegmentColor flag_color{255, 255, 255};
    if (isNumberedTeam(flag_team)) {
        Color const c = paletteTeam(palette, flag_team).effect;
        flag_color = SegmentColor{c.r, c.g, c.b};
    }
    return {HudTextSegment{"has the "}, HudTextSegment{"flag", flag_color}};
}

/// \brief The two text rows of one score-box flag column.
struct ScoreFlagTexts {
    std::string row1_text;
    ImU32 row1_color = IM_COL32(255, 255, 255, 255);
    std::vector<HudTextSegment> row2_segments;
};

/// \brief The text rows of `flag`'s score-box column; unset while the flag is at home.
/// \detail k_carried: row 1 the carrier's name, white or the carrier's team effect colour when
///   the carrier's team is numbered, row 2 `scoreFlagCarriedSegments` for the flag's team.
///   k_flying and k_dropped: row 1 "dropped", row 2 "back in <ceil(return_remaining_s)> s".
std::optional<ScoreFlagTexts> scoreFlagTexts(ColorPalette const& palette,
                                             FlagStatusView const& flag) {
    ScoreFlagTexts texts;
    if (flag.phase == FlagPhase::k_carried) {
        texts.row1_text = flag.carrier_name;
        texts.row2_segments = scoreFlagCarriedSegments(palette, flag.team_id);
        if (isNumberedTeam(flag.carrier_team)) {
            texts.row1_color =
                colorU32FromPalette(paletteTeam(palette, flag.carrier_team).effect, 1.0f);
        }
    } else if (flag.phase == FlagPhase::k_flying || flag.phase == FlagPhase::k_dropped) {
        texts.row1_text = "dropped";
        texts.row2_segments.push_back(HudTextSegment{
            "back in " +
            std::to_string(static_cast<long long>(std::ceil(flag.return_remaining_s))) + " s"});
    } else {
        return std::nullopt;
    }
    return texts;
}

// ISSUE 26-09-15-03 CTF flag highlight, score bar and carried-flag art
// ISSUE 26-12-06-29 the score digit lags a flag capture
void drawScoreElement(HudState const& hud_state, ColorPalette const& palette,
                      render::HudRect const& rect, render::HudElement const& e) {
    MatchHudView const& match = *hud_state.match;
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    if (e.bg.a != 0) draw_list->AddRectFilled(box_min, box_max, bgColorU32(hud_state, palette, e));
    if (e.border_px > 0.0f) {
        draw_list->AddRect(box_min, box_max, borderColorU32(hud_state, palette, e), 0.0f, 0,
                           e.border_px);
    }

    constexpr float k_score_ref_w = 440.0f;
    constexpr float k_score_font_px = 28.0f;
    constexpr float k_score_sub_font_px = 14.0f;
    float const scale = rect.w / k_score_ref_w;
    float const centre_x0 = rect.x + 160.0f * scale;
    float const centre_x1 = rect.x + 280.0f * scale;
    float const centre_cx = (centre_x0 + centre_x1) * 0.5f;

    // Centre row 1: team scores, each in its own team colour, separated by white ':' glyphs.
    struct ScoreSegment {
        std::string text;
        ImU32 color;
    };
    std::vector<ScoreSegment> segments;
    if (match.solo) {
        constexpr ImU32 k_own_color = IM_COL32(255, 255, 255, 255);
        constexpr ImU32 k_other_color = IM_COL32(170, 170, 170, 255);
        if (match.solo_scores.empty()) segments.push_back({"0", k_own_color});
        for (std::size_t i = 0; i < match.solo_scores.size(); ++i) {
            if (i > 0) segments.push_back({" : ", k_own_color});
            SoloScoreView const& entry = match.solo_scores[i];
            segments.push_back(
                {std::to_string(entry.score), entry.own ? k_own_color : k_other_color});
        }
    } else if (match.team_scores.empty()) {
        segments.push_back({"0", IM_COL32(255, 255, 255, 255)});
    } else {
        for (std::size_t i = 0; i < match.team_scores.size(); ++i) {
            if (i > 0) segments.push_back({":", IM_COL32(255, 255, 255, 255)});
            ImU32 const team_color = colorU32FromPalette(
                paletteTeam(palette, static_cast<std::uint8_t>(i + 1)).effect, 1.0f);
            segments.push_back({std::to_string(match.team_scores[i]), team_color});
        }
    }
    float total_w = 0.0f;
    for (ScoreSegment const& seg : segments)
        total_w += calcTextSizeAt(seg.text.c_str(), k_score_font_px).x;
    float cursor_x = centre_cx - total_w * 0.5f;
    float const row1_y = rect.y + 4.0f;
    for (ScoreSegment const& seg : segments) {
        addTextWithHalo(draw_list, ImVec2(cursor_x, row1_y), seg.color, seg.text.c_str(),
                        k_score_font_px);
        cursor_x += calcTextSizeAt(seg.text.c_str(), k_score_font_px).x;
    }

    // Centre row 2: phase text.
    drawCenteredText(draw_list, centre_cx, row1_y + k_score_font_px + 2.0f, k_score_sub_font_px,
                     IM_COL32(220, 220, 220, 255), scorePhaseText(match));

    // Side columns: team 1's flag on the left, team 2's on the right.
    float const left_x = rect.x + 8.0f;
    float const right_x = rect.x + rect.w - 8.0f;
    float const side_row1_y = rect.y + 8.0f;
    float const side_row2_y = side_row1_y + k_score_sub_font_px + 2.0f;
    if (match.solo) {
        if (!match.solo_flag) return;
        std::optional<ScoreFlagTexts> const texts = scoreFlagTexts(palette, *match.solo_flag);
        if (!texts) return;
        draw_list->PushClipRect(ImVec2(left_x, rect.y), ImVec2(centre_x0 - 4.0f, rect.y + rect.h),
                                true);
        addTextWithHalo(draw_list, ImVec2(left_x, side_row1_y), texts->row1_color,
                        texts->row1_text.c_str(), k_score_sub_font_px);
        drawTextSegments(draw_list, texts->row2_segments, left_x, side_row2_y, k_score_sub_font_px,
                         SDL_FColor{220.0f / 255.0f, 220.0f / 255.0f, 220.0f / 255.0f, 1.0f}, 1.0f);
        draw_list->PopClipRect();
        return;
    }
    for (FlagStatusView const& flag : match.flags) {
        bool const left_side = flag.team_id == 1;
        if (!left_side && flag.team_id != 2) continue;

        std::optional<ScoreFlagTexts> const texts = scoreFlagTexts(palette, flag);
        if (!texts) continue;
        std::string const& row1_text = texts->row1_text;
        std::vector<HudTextSegment> const& row2_segments = texts->row2_segments;
        ImU32 const row1_color = texts->row1_color;

        ImVec2 const row1_size = calcTextSizeAt(row1_text.c_str(), k_score_sub_font_px);
        float const row2_w = segmentsWidth(row2_segments, k_score_sub_font_px);
        float const row1_x = left_side ? left_x : right_x - row1_size.x;
        float const row2_x = left_side ? left_x : right_x - row2_w;
        addTextWithHalo(draw_list, ImVec2(row1_x, side_row1_y), row1_color, row1_text.c_str(),
                        k_score_sub_font_px);
        drawTextSegments(draw_list, row2_segments, row2_x, side_row2_y, k_score_sub_font_px,
                         SDL_FColor{220.0f / 255.0f, 220.0f / 255.0f, 220.0f / 255.0f, 1.0f}, 1.0f);
    }
}

// ISSUE 26-11-10-21 Compass labels and keymap captions are about 6 px glyphs at 720p
void drawCompassElement(HudState const& hud_state, ColorPalette const& palette,
                        render::HudRect const& rect, render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    if (e.bg.a != 0) draw_list->AddRectFilled(box_min, box_max, bgColorU32(hud_state, palette, e));

    PlayerState const& snapshot = hud_state.snapshot;
    std::vector<render::CompassTarget> targets;
    for (FlagState const& flag : *hud_state.flags) {
        double const dx = static_cast<double>(toMillimeters(flag.live.position.x)) -
                          static_cast<double>(toMillimeters(snapshot.live.body.position.x));
        double const dy = static_cast<double>(toMillimeters(flag.live.position.y)) -
                          static_cast<double>(toMillimeters(snapshot.live.body.position.y));
        // A flag within 1 m horizontally has no meaningful bearing to point at.
        if (std::sqrt(dx * dx + dy * dy) < 1000.0) continue;
        targets.push_back(render::CompassTarget{std::atan2(dy, dx), flagTeam(flag)});
    }
    double const fov_rad = hud_state.fov_deg * std::numbers::pi / 180.0;
    std::vector<render::CompassMark> const marks =
        render::compassMarks(*hud_state.compass_yaw_rad, fov_rad, targets);

    constexpr float k_baseline_frac = 0.70f;
    float const baseline_y = rect.y + rect.h * k_baseline_frac;
    draw_list->AddLine(ImVec2(rect.x, baseline_y), ImVec2(rect.x + rect.w, baseline_y),
                       IM_COL32(255, 255, 255, 160), 1.0f);
    for (render::CompassMark const& mark : marks) {
        float const x = rect.x + mark.x_frac * rect.w;
        switch (mark.kind) {
            case render::CompassMarkKind::k_major:
            case render::CompassMarkKind::k_minor: {
                bool const major = mark.kind == render::CompassMarkKind::k_major;
                float const tick_h = major ? 12.0f : 6.0f;
                ImU32 const tick_color =
                    major ? IM_COL32(255, 255, 255, 200) : IM_COL32(255, 255, 255, 120);
                // A 1 px dark halo under the tick line itself, the same reason the labels get
                // one: a thin white line barely registers against a bright sky.
                draw_list->AddLine(ImVec2(x, baseline_y), ImVec2(x, baseline_y - tick_h),
                                   IM_COL32(0, 0, 0, 160), 3.0f);
                draw_list->AddLine(ImVec2(x, baseline_y), ImVec2(x, baseline_y - tick_h),
                                   tick_color, 1.0f);
                if (major && mark.label[0] != '\0') {
                    ImVec2 const label_size = calcTextSizeAt(mark.label, 10.0f);
                    // Clamped inside the bar's own rect -- an edge tick's label would otherwise
                    // start outside the left border or run under the right one.
                    float const label_x =
                        std::clamp(x - label_size.x * 0.5f, rect.x, rect.x + rect.w - label_size.x);
                    addTextWithHalo(draw_list,
                                    ImVec2(label_x, baseline_y - tick_h - label_size.y - 2.0f),
                                    IM_COL32(255, 255, 255, 220), mark.label, 10.0f);
                }
                break;
            }
            case render::CompassMarkKind::k_target: {
                ImU32 const color =
                    colorU32FromPalette(paletteTeam(palette, mark.team_id).effect, 1.0f);
                if (mark.side == 0) {
                    // Inset 3 px off the top/bottom borders with a small triangular head, own and
                    // enemy ticks alike -- a full-height tick in the local team's own hue is the
                    // same colour as a team_border=1 outline and, run edge to edge, visually
                    // splits the bar into two boxes instead of reading as a mark on it.
                    constexpr float k_flag_tick_inset_px = 3.0f;
                    constexpr float k_flag_tick_half_w_px = 2.0f;
                    constexpr float k_flag_tick_head_px = 6.0f;
                    float const tick_top = rect.y + k_flag_tick_inset_px;
                    float const tick_bottom = rect.y + rect.h - k_flag_tick_inset_px;
                    draw_list->AddRectFilled(ImVec2(x - k_flag_tick_half_w_px, tick_top),
                                             ImVec2(x + k_flag_tick_half_w_px, tick_bottom), color);
                    draw_list->AddTriangleFilled(ImVec2(x - k_flag_tick_half_w_px - 1.0f, tick_top),
                                                 ImVec2(x + k_flag_tick_half_w_px + 1.0f, tick_top),
                                                 ImVec2(x, tick_top - k_flag_tick_head_px), color);
                } else {
                    // Inset 1 px off the exact edge so the whole triangle sits inside the bar,
                    // flush to the border stroke drawn below rather than straddling it.
                    constexpr float k_arrow_border_inset_px = 1.0f;
                    float const arrow_x = mark.side < 0 ? rect.x + k_arrow_border_inset_px
                                                        : rect.x + rect.w - k_arrow_border_inset_px;
                    float const dir = mark.side < 0 ? 1.0f : -1.0f;
                    float const cy = rect.y + rect.h * 0.5f;
                    draw_list->AddTriangleFilled(ImVec2(arrow_x, cy - 5.0f),
                                                 ImVec2(arrow_x, cy + 5.0f),
                                                 ImVec2(arrow_x + dir * 8.0f, cy), color);
                }
                break;
            }
        }
    }

    if (e.border_px > 0.0f) {
        draw_list->AddRect(box_min, box_max, borderColorU32(hud_state, palette, e), 0.0f, 0,
                           e.border_px);
    }
}

/// \brief The tone's own colour (render/visuals.hpp's k_banner_good/bad/neutral_color), what a
///   segment with no colour of its own (`HudTextSegment::color == nullopt`) draws in.
SDL_FColor toneColor(AnnouncementTone tone) {
    if (tone == AnnouncementTone::k_good) return k_banner_good_color;
    if (tone == AnnouncementTone::k_bad) return k_banner_bad_color;
    return k_banner_neutral_color;
}

// ISSUE 26-09-15-02 Fix event-feed and flag-word colour collisions
// ISSUE 26-09-20-05 Fix HUD overlaps and contrast over bright ground
void drawAnnounceElement(HudState const& hud_state, render::HudRect const& rect,
                         render::HudElement const& e, float viewport_w, float viewport_h) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    std::optional<render::HudRect> score_rect;
    if (hud_state.layout != nullptr) {
        for (render::HudElement const& candidate : hud_state.layout->elements) {
            if (!candidate.enabled || candidate.type != render::HudElementType::k_score) continue;
            score_rect = resolveHudRect(candidate, viewport_w, viewport_h, 0.0f, 0.0f);
            break;
        }
    }
    if (score_rect.has_value()) {
        draw_list->PushClipRect(ImVec2(score_rect->x, 0.0f),
                                ImVec2(score_rect->x + score_rect->w, viewport_h), true);
    }
    float y = rect.y;
    for (HudAnnouncement const& line : hud_state.announcements) {
        SDL_FColor const tone_color = toneColor(line.tone);
        float const width = segmentsWidth(line.segments, e.font_px);
        drawTextSegments(draw_list, line.segments, rect.x - width * 0.5f, y, e.font_px, tone_color,
                         line.alpha);
        y += e.font_px + 6.0f;
    }
    if (score_rect.has_value()) draw_list->PopClipRect();
}

/// \brief Draws the `eventlog` element: `hud_state.event_log`'s lines in their order (oldest
///   first, newest at the bottom), top-aligned top-to-bottom and RIGHT-aligned (flush with the
///   box's own right edge) within each line -- the mirror of drawAnnounceElement's centred layout,
///   but right- rather than centre-aligned since this box sits flush against the screen's own right
///   edge, not its middle.
/// \detail Backed by the same translucent plate `chat` draws (`k_hud_panel_bg_alpha`, unless
///   `bg=` overrides it), sized to the lines shown: render::eventLogPlateRect(rect, the shown
///   lines' widths, e.font_px), right edge flush with `rect`'s, as wide as the widest line plus
///   k_event_log_plate_pad_x_px on each side and as tall as the lines, never beyond `rect`. Line
///   i is right-aligned k_event_log_plate_pad_x_px inside the plate, its top at rect.y + i *
///   (e.font_px + k_event_log_line_gap_px) + k_event_log_line_gap_px / 2. Clipped to the full
///   `rect` (PushClipRect) so a line longer than the box -- an oversized name, say -- never spills
///   out over whatever sits to the box's own left rather than running off past it; a clipped line
///   reads as its own right-hand (newest-content) end, effectively ellipsised at the left without
///   literal ellipsis glyphs. Draws nothing at all -- not even the backing plate/border -- while
///   `hud_state.event_log` is empty (a 520x240 translucent rectangle would darken whatever sits
///   behind it -- the 3D scene and any other HUD element in that corner -- with no text to justify
///   it).
/// \todo ISSUE 26-09-15-01 Event log layout, timing constants and plate polish
/// \todo ISSUE 26-09-15-02 Fix event-feed and flag-word colour collisions
/// \todo ISSUE 26-09-20-05 Fix HUD overlaps and contrast over bright ground
// ISSUE 26-11-11-00 Event log: two 32-byte names cut the killer, not only the bonus
// ISSUE 26-12-06-16 names drawn double-struck, a stale name that never fades
void drawEventLogElement(HudState const& hud_state, ColorPalette const& palette,
                         render::HudRect const& rect, render::HudElement const& e) {
    if (hud_state.event_log.empty()) return;
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    std::vector<float> line_widths;
    line_widths.reserve(hud_state.event_log.size());
    for (HudAnnouncement const& line : hud_state.event_log) {
        line_widths.push_back(segmentsWidth(line.segments, e.font_px));
    }
    render::HudRect const plate = render::eventLogPlateRect(rect, line_widths, e.font_px);
    ImVec2 const box_min(plate.x, plate.y);
    ImVec2 const box_max(plate.x + plate.w, plate.y + plate.h);
    ImU32 const plate_color =
        e.bg.a != 0 ? colorU32(e.bg)
                    : IM_COL32(0, 0, 0, static_cast<int>(k_hud_panel_bg_alpha * 255.0f + 0.5f));
    draw_list->AddRectFilled(box_min, box_max, plate_color);
    draw_list->PushClipRect(ImVec2(rect.x, rect.y), ImVec2(rect.x + rect.w, rect.y + rect.h), true);
    float const text_right = plate.x + plate.w - render::k_event_log_plate_pad_x_px;
    float y = rect.y + (render::k_event_log_line_gap_px / 2.0f);
    for (std::size_t i = 0; i < hud_state.event_log.size(); ++i) {
        HudAnnouncement const& line = hud_state.event_log[i];
        SDL_FColor const tone_color = toneColor(line.tone);
        drawTextSegments(draw_list, line.segments, text_right - line_widths[i], y, e.font_px,
                         tone_color, line.alpha);
        y += e.font_px + render::k_event_log_line_gap_px;
    }
    draw_list->PopClipRect();
    if (e.border_px > 0.0f) {
        draw_list->AddRect(box_min, box_max, borderColorU32(hud_state, palette, e), 0.0f, 0,
                           e.border_px);
    }
}

/// \brief `color` with its alpha multiplied by `alpha_scale`.
ImU32 scaleAlpha(ImU32 color, float alpha_scale) {
    auto const a = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFFu);
    auto const scaled = static_cast<ImU32>(std::clamp(a * alpha_scale, 0.0f, 255.0f) + 0.5f);
    return (color & ~IM_COL32_A_MASK) | (scaled << IM_COL32_A_SHIFT);
}

/// \brief Draws a `voice_timers` element: the side's rows (`e.timers`), those HudState holds
///   for the untargeted box (`offense_timers` or `defense_timers`) for `e.team == 0` and those of
///   team `e.team` otherwise, in a box as tall as its rows, as drawHudLayout's Doxygen describes;
///   nothing without rows or when not one row fits in `rect.h`.
/// \detail Row pitch `font_px + 3`, padding 4 px; the box fill and outline take the largest
///   drawn row alpha so the box fades out with its last row (the blink never dims the box). Each
///   row right-aligns its seconds, then its call 6 px left of them, then starts the speaker's
///   name at the text start (after the offense box's mark cell, at the padding in the defense
///   box); the call and the name are each cut to whole characters with a trailing "..."
///   (`render::fitTextWithEllipsis`) so the call never reaches left of the text start and the
///   name ends at least 6 px before the call. A bright row draws each text twice, 1 px apart, and
///   counts that pixel in its widths.
void drawVoiceTimersElement(HudState const& hud_state, ColorPalette const& palette,
                            render::HudRect const& rect, render::HudElement const& e) {
    bool const offense = e.timers != render::HudTimerSide::k_defense;
    std::vector<HudVoiceTimer> const& rows =
        e.team == 0 ? (offense ? hud_state.offense_timers : hud_state.defense_timers)
                    : (offense ? hud_state.team_offense_timers
                               : hud_state.team_defense_timers)[e.team - 1U];
    std::uint8_t const colour_team = e.team == 0 ? hud_state.local_team : e.team;
    float const pad = 4.0f;
    float const gap = 6.0f;
    float const pitch = e.font_px + 3.0f;
    auto const fitting = static_cast<std::size_t>(std::max(0.0f, (rect.h - 2.0f * pad) / pitch));
    std::size_t const shown = std::min(rows.size(), fitting);
    if (shown == 0) return;
    float alpha = 0.0f;
    for (std::size_t i = 0; i < shown; ++i) alpha = std::max(alpha, rows[i].alpha);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + static_cast<float>(shown) * pitch + 2.0f * pad);
    if (e.bg.a != 0) {
        draw_list->AddRectFilled(box_min, box_max,
                                 scaleAlpha(bgColorU32(palette, e, colour_team), alpha));
    }
    if (e.border_px > 0.0f) {
        draw_list->AddRect(box_min, box_max,
                           scaleAlpha(borderColorU32(palette, e, colour_team), alpha), 0.0f, 0,
                           e.border_px);
    }
    float const text_x = offense ? rect.x + pad + e.font_px + gap : rect.x + pad;
    float const right = rect.x + rect.w - pad;
    for (std::size_t i = 0; i < shown; ++i) {
        HudVoiceTimer const& row = rows[i];
        float const y = rect.y + pad + static_cast<float>(i) * pitch;
        float const bold = row.bright ? 1.0f : 0.0f;
        float const text_alpha = row.alpha * (row.blink_off ? 0.3f : 1.0f);
        ImU32 const color = scaleAlpha(
            row.bright ? IM_COL32(255, 255, 255, 255) : IM_COL32(200, 200, 200, 255), text_alpha);
        auto const text_width = [&](std::string const& text) {
            return calcTextSizeAt(text.c_str(), e.font_px).x + bold;
        };
        auto const draw_text = [&](float x, std::string const& text) {
            addTextAt(draw_list, ImVec2(x, y), color, text.c_str(), e.font_px);
            if (row.bright)
                addTextAt(draw_list, ImVec2(x + 1.0f, y), color, text.c_str(), e.font_px);
        };
        std::int64_t const seconds =
            row.remaining_ns > 0 ? (row.remaining_ns + 999'999'999) / 1'000'000'000 : 0;
        std::string const seconds_text = std::to_string(seconds) + "s";
        float const seconds_x = right - text_width(seconds_text);
        draw_text(seconds_x, seconds_text);
        std::string const what =
            render::fitTextWithEllipsis(row.what, seconds_x - gap - text_x, text_width);
        float const what_x = seconds_x - gap - text_width(what);
        if (!what.empty()) draw_text(what_x, what);
        std::string const name =
            render::fitTextWithEllipsis(row.speaker_name, what_x - gap - text_x, text_width);
        if (!name.empty()) draw_text(text_x, name);
        if (!offense) continue;
        float const cx = rect.x + pad + e.font_px * 0.5f;
        float const cy = y + e.font_px * 0.5f;
        if (row.mark == render::SpectatorStatus::k_dead) {
            drawSkullSymbol(draw_list, ImVec2(cx, cy), 0.8f * e.font_px, color);
        } else if (row.mark == render::SpectatorStatus::k_flag) {
            float const flag_h = 0.9f * e.font_px;
            drawOverviewFlagSymbol(draw_list, ImVec2(cx - 0.375f * flag_h, cy + 0.5f * flag_h),
                                   flag_h, 1.0f, paletteTeam(palette, row.flag_team).effect, true,
                                   text_alpha);
        }
    }
}

/// \brief `team`'s resolved effect colour (`paletteTeam(palette, team).effect`) at `alpha`.
ImU32 teamEffectU32(ColorPalette const& palette, std::uint8_t team, float alpha) {
    return colorU32FromPalette(paletteTeam(palette, team).effect, alpha);
}

/// \brief Draws a spectator-HUD element's backdrop: the `bg` fill in `bg_color` (when `bg` is not
///   transparent), then the `border` outline in `border_color` when `border_px > 0`.
void drawSpectatorBackdrop(ImDrawList* draw_list, render::HudRect const& rect,
                           render::HudElement const& e, ImU32 bg_color, ImU32 border_color) {
    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    if (e.bg.a != 0) draw_list->AddRectFilled(box_min, box_max, bg_color);
    if (e.border_px > 0.0f) {
        draw_list->AddRect(box_min, box_max, border_color, 0.0f, 0, e.border_px);
    }
}

/// \brief Draws the suit's overview symbol shape (render::overviewSymbolOutline of
///   `overviewSymbolShape(suit, false)`, half-extent `max(1, rect.h * 0.3)`, pointing up) centred
///   in `rect`, filled in `color`, with no rim.
void drawRowSuitGlyph(ImDrawList* draw_list, render::HudRect const& rect, suit::SuitType suit,
                      ImU32 color) {
    ImVec2 const center(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
    std::vector<render::OverviewScreenPoint> const outline = render::overviewSymbolOutline(
        render::overviewSymbolShape(suit, false), std::max(1.0f, rect.h * 0.3f),
        render::OverviewScreenPoint{0.0f, -1.0f});
    std::vector<ImVec2> points;
    points.reserve(outline.size());
    for (render::OverviewScreenPoint const& p : outline) {
        points.emplace_back(center.x + p.x, center.y + p.y);
    }
    draw_list->AddConvexPolyFilled(points.data(), static_cast<int>(points.size()), color);
}

/// \brief Draws one thin vital bar: dark track, `fraction` filled from the left in `color`, both
///   at `alpha_scale` of their alpha.
void drawRowBar(ImDrawList* draw_list, render::HudRect const& rect, float fraction, ImU32 color,
                float alpha_scale) {
    ImVec2 const origin(rect.x, rect.y);
    ImVec2 const end(rect.x + rect.w, rect.y + rect.h);
    draw_list->AddRectFilled(origin, end, scaleAlpha(IM_COL32(40, 40, 40, 200), alpha_scale));
    float const filled = rect.w * std::clamp(fraction, 0.0f, 1.0f);
    if (filled > 0.0f) {
        draw_list->AddRectFilled(origin, ImVec2(rect.x + filled, end.y),
                                 scaleAlpha(color, alpha_scale));
    }
}

/// \brief Draws one resolved spectator row into its `RowLayout`; a dead row at half alpha, the
///   followed row outlined 1 px white.
void drawSpectatorRow(ImDrawList* draw_list, ColorPalette const& palette,
                      render::RowLayout const& layout, render::SpectatorRow const& row,
                      float font_px, render::SpeedUnit unit) {
    float const alpha_scale = row.status == render::SpectatorStatus::k_dead ? 0.5f : 1.0f;
    ImU32 const white = scaleAlpha(IM_COL32(255, 255, 255, 255), alpha_scale);
    drawRowSuitGlyph(draw_list, layout.suit, row.suit,
                     teamEffectU32(palette, row.team, alpha_scale));
    float const text_y = layout.row.y + (layout.row.h - font_px) * 0.5f;
    if (layout.name.w > 0.0f) {
        draw_list->PushClipRect(
            ImVec2(layout.name.x, layout.name.y),
            ImVec2(layout.name.x + layout.name.w, layout.name.y + layout.name.h), true);
        addTextAt(draw_list, ImVec2(layout.name.x, text_y), white, row.name.c_str(), font_px);
        draw_list->PopClipRect();
    }
    drawRowBar(draw_list, layout.health, row.health, naturalBarColor(render::HudBarStat::k_health),
               alpha_scale);
    drawRowBar(draw_list, layout.shield, row.shield, naturalBarColor(render::HudBarStat::k_shield),
               alpha_scale);
    drawRowBar(draw_list, layout.energy, row.energy, naturalBarColor(render::HudBarStat::k_energy),
               alpha_scale);
    drawMonospaced(draw_list, ImVec2(layout.weapon.x, text_y), font_px, row.weapon_badge,
                   render::k_weapon_badge_cells, white);
    std::string const speed_text = row.status == render::SpectatorStatus::k_dead
                                       ? std::string()
                                       : render::spectatorSpeedText(row.speed_mm_s, unit);
    drawMonospaced(draw_list, ImVec2(layout.speed.x, text_y), font_px, speed_text,
                   render::k_speed_cells, white);
    ImVec2 const status_center(layout.status.x + layout.status.w * 0.5f,
                               layout.status.y + layout.status.h * 0.5f);
    if (row.status == render::SpectatorStatus::k_dead) {
        drawSkullSymbol(draw_list, status_center, layout.status.h * 0.7f, white);
    } else if (row.status == render::SpectatorStatus::k_flag) {
        float const flag_h = layout.status.h * 0.6f;
        ImVec2 const base(status_center.x - flag_h * 0.375f, status_center.y + flag_h * 0.5f);
        drawOverviewFlagSymbol(draw_list, base, flag_h, 1.0f,
                               paletteTeam(palette, row.flag_team).effect, true);
    }
    if (row.followed) {
        draw_list->AddRect(ImVec2(layout.row.x, layout.row.y),
                           ImVec2(layout.row.x + layout.row.w, layout.row.y + layout.row.h),
                           IM_COL32(255, 255, 255, 255), 0.0f, 0, 1.0f);
    }
}

/// \brief `name` in upper case (ASCII).
std::string upperCased(std::string_view name) {
    std::string out(name);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

/// \brief Draws a `player_list` element: backdrop (the background in the list's own team colour
///   when `team_bg`, the border in its own team's effect colour when `team_border`), the title
///   (the upper-cased `k_team_names` entry of the list's team, "PLAYERS" for team 0), then one row
///   per matching entry of `hud_state.spectator_rows` that fits
///   (render/spectator_hud_geometry.hpp's playerListRows).
void drawPlayerListElement(HudState const& hud_state, ColorPalette const& palette,
                           render::HudRect const& rect, render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    drawSpectatorBackdrop(draw_list, rect, e, bgColorU32(palette, e, e.team),
                          borderColorU32(palette, e, e.team));
    float const row_h = e.font_px * render::k_player_row_height_em;
    std::string const title = isNumberedTeam(e.team) ? upperCased(k_team_names[e.team]) : "PLAYERS";
    ImU32 const title_color = isNumberedTeam(e.team) ? teamEffectU32(palette, e.team, 1.0f)
                                                     : IM_COL32(255, 255, 255, 255);
    addTextWithHalo(draw_list, ImVec2(rect.x + row_h * 0.2f, rect.y + (row_h - e.font_px) * 0.5f),
                    title_color, title.c_str(), e.font_px);
    std::size_t const listed = render::rowsForTeam(*hud_state.spectator_rows, e.team).size();
    std::vector<render::SpectatorRow> const rows = render::shownListRows(
        *hud_state.spectator_rows, e.team, render::playerListCapacity(rect, e.font_px));
    std::vector<render::RowLayout> const layouts =
        render::playerListRows(rect, e.font_px, rows.size());
    if (listed > rows.size()) {
        std::string const more = "+" + std::to_string(listed - rows.size());
        ImVec2 const more_size = calcTextSizeAt(more.c_str(), e.font_px);
        addTextWithHalo(draw_list,
                        ImVec2(rect.x + rect.w - row_h * 0.2f - more_size.x,
                               rect.y + (row_h - e.font_px) * 0.5f),
                        IM_COL32(255, 255, 255, 255), more.c_str(), e.font_px);
    }
    for (std::size_t i = 0; i < layouts.size(); ++i) {
        drawSpectatorRow(draw_list, palette, layouts[i], rows[i], e.font_px, hud_state.speed_unit);
    }
}

/// \brief The tick colour of a timeline marker kind.
ImU32 timelineMarkerColor(TimelineMarkerKind kind) {
    switch (kind) {
        case TimelineMarkerKind::k_midair:
            return IM_COL32(255, 150, 40, 255);
        case TimelineMarkerKind::k_capture:
            return IM_COL32(255, 230, 80, 255);
        case TimelineMarkerKind::k_multi_kill:
            return IM_COL32(240, 70, 70, 255);
        case TimelineMarkerKind::k_long_pass:
            return IM_COL32(80, 210, 255, 255);
        case TimelineMarkerKind::k_flag_denial:
            return IM_COL32(90, 230, 130, 255);
    }
    return IM_COL32(255, 255, 255, 255);
}

/// \brief Draws `playback.markers` (nothing when null) on the timeline `layout` of `rect`: one
///   tick per marker from `rect.y` to the bar's top, `max(2, rect.h * 0.06)` px wide, filled when
///   exact and outlined otherwise; when the mouse is inside the rect's rows and within
///   `k_marker_hit_px` of the bar's span, the marker `markerUnderCursor` picks draws 2 px wider
///   and its label draws at `font_px`, centred on the tick, 4 px above the rect, clamped
///   horizontally inside the display.
void drawTimelineMarkers(ImDrawList* draw_list, PlaybackView const& playback,
                         render::HudRect const& rect, render::TimelineLayout const& layout,
                         float font_px) {
    if (!playback.markers) return;
    std::vector<TimelineMarker> const& markers = *playback.markers;
    double const span = static_cast<double>(playback.end_ns - playback.start_ns);
    ImVec2 const mouse = ImGui::GetIO().MousePos;
    std::optional<std::size_t> hovered;
    if (mouse.y >= rect.y && mouse.y <= rect.y + rect.h &&
        mouse.x >= layout.bar.x - k_marker_hit_px &&
        mouse.x <= layout.bar.x + layout.bar.w + k_marker_hit_px) {
        hovered = markerUnderCursor(markers, playback.start_ns, playback.end_ns, layout.bar.x,
                                    layout.bar.w, mouse.x);
    }
    float const tick_w = std::max(2.0f, rect.h * 0.06f);
    for (std::size_t i = 0; i < markers.size(); ++i) {
        TimelineMarker const& marker = markers[i];
        double const fraction =
            span > 0.0 ? std::clamp(static_cast<double>(marker.time_ns - playback.start_ns) / span,
                                    0.0, 1.0)
                       : 0.0;
        float const x = layout.bar.x + static_cast<float>(fraction) * layout.bar.w;
        float const half_w = (tick_w + (hovered == i ? 2.0f : 0.0f)) * 0.5f;
        ImVec2 const tick_min(x - half_w, rect.y);
        ImVec2 const tick_max(x + half_w, layout.bar.y);
        ImU32 const color = timelineMarkerColor(marker.kind);
        if (marker.exact) {
            draw_list->AddRectFilled(tick_min, tick_max, color);
        } else {
            draw_list->AddRect(tick_min, tick_max, color);
        }
    }
    if (!hovered) return;
    TimelineMarker const& marker = markers[*hovered];
    double const fraction =
        std::clamp(static_cast<double>(marker.time_ns - playback.start_ns) / span, 0.0, 1.0);
    float const x = layout.bar.x + static_cast<float>(fraction) * layout.bar.w;
    ImVec2 const size = calcTextSizeAt(marker.label.c_str(), font_px);
    ImVec2 const display = ImGui::GetIO().DisplaySize;
    render::HudPoint const origin =
        render::timelineLabelOrigin(x, size.x, size.y, rect, display.x, display.y);
    addTextWithHalo(draw_list, ImVec2(origin.x, origin.y), IM_COL32(255, 255, 255, 255),
                    marker.label.c_str(), font_px);
}

/// \brief Draws a `timeline` element: track and played fill in the rect's middle third, the
///   highlight markers' ticks (`drawTimelineMarkers`), a handle at the playback position, the
///   position clock left of the rect and the duration right of it.
void drawTimelineElement(PlaybackView const& playback, render::HudRect const& rect,
                         render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    drawSpectatorBackdrop(draw_list, rect, e, colorU32(e.bg), colorU32(e.color));
    double const span = static_cast<double>(playback.end_ns - playback.start_ns);
    double const fraction =
        span > 0.0 ? static_cast<double>(playback.position_ns - playback.start_ns) / span : 0.0;
    render::TimelineLayout const layout = render::timelineLayout(rect, fraction);
    ImVec2 const bar_min(layout.bar.x, layout.bar.y);
    ImVec2 const bar_max(layout.bar.x + layout.bar.w, layout.bar.y + layout.bar.h);
    draw_list->AddRectFilled(bar_min, bar_max, IM_COL32(40, 40, 40, 200));
    draw_list->AddRectFilled(bar_min, ImVec2(layout.handle_x, bar_max.y),
                             IM_COL32(200, 200, 200, 230));
    draw_list->AddRect(bar_min, bar_max, IM_COL32(200, 200, 200, 255));
    drawTimelineMarkers(draw_list, playback, rect, layout, e.font_px);
    float const handle_half_w = std::max(3.0f, rect.h * 0.15f);
    draw_list->AddRectFilled(ImVec2(layout.handle_x - handle_half_w, rect.y),
                             ImVec2(layout.handle_x + handle_half_w, rect.y + rect.h),
                             IM_COL32(255, 255, 255, 255), 2.0f);
    std::string const position_text =
        render::playbackClockText(playback.position_ns - playback.start_ns);
    std::string const duration_text =
        render::playbackClockText(playback.end_ns - playback.start_ns);
    ImVec2 const position_size = calcTextSizeAt(position_text.c_str(), e.font_px);
    float const text_y = rect.y + (rect.h - e.font_px) * 0.5f;
    addTextWithHalo(draw_list,
                    ImVec2(rect.x - render::k_timeline_clock_gap_px - position_size.x, text_y),
                    IM_COL32(255, 255, 255, 255), position_text.c_str(), e.font_px);
    addTextWithHalo(draw_list, ImVec2(rect.x + rect.w + render::k_timeline_clock_gap_px, text_y),
                    IM_COL32(255, 255, 255, 255), duration_text.c_str(), e.font_px);
}

/// \brief Draws one square HUD button: a dark translucent plate with a light rim, slightly inset.
void drawHudButton(ImDrawList* draw_list, render::HudRect const& button) {
    float const inset = std::max(1.0f, button.w * 0.06f);
    ImVec2 const button_min(button.x + inset, button.y + inset);
    ImVec2 const button_max(button.x + button.w - inset, button.y + button.h - inset);
    draw_list->AddRectFilled(button_min, button_max, IM_COL32(0, 0, 0, 160), 4.0f);
    draw_list->AddRect(button_min, button_max, IM_COL32(200, 200, 200, 255), 4.0f);
}

/// \brief Draws `text` centred in `rect`, white with a halo.
void drawCenteredInRect(ImDrawList* draw_list, render::HudRect const& rect, char const* text,
                        float font_px) {
    ImVec2 const size = calcTextSizeAt(text, font_px);
    addTextWithHalo(draw_list,
                    ImVec2(rect.x + (rect.w - size.x) * 0.5f, rect.y + (rect.h - size.y) * 0.5f),
                    IM_COL32(255, 255, 255, 255), text, font_px);
}

/// \brief Draws a `queue` element: its backdrop (bg, border) and one line centred in `rect`,
///   "in queue: #<queue_position>" when queue_position > 0 else "spectating", followed by
///   " | up next: <up_next_name>" when that is non-empty, in `color` at `font`, clipped to `rect`.
void drawQueueElement(unbound::MatchHudView const& match, render::HudRect const& rect,
                      render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    drawSpectatorBackdrop(draw_list, rect, e, colorU32(e.bg), colorU32(e.color));
    std::string line = match.queue_position > 0
                           ? "in queue: #" + std::to_string(match.queue_position)
                           : std::string("spectating");
    if (!match.up_next_name.empty()) line += " | up next: " + match.up_next_name;
    ImVec2 const size = calcTextSizeAt(line.c_str(), e.font_px);
    draw_list->PushClipRect(ImVec2(rect.x, rect.y), ImVec2(rect.x + rect.w, rect.y + rect.h), true);
    addTextWithHalo(draw_list,
                    ImVec2(rect.x + (rect.w - size.x) * 0.5f, rect.y + (rect.h - size.y) * 0.5f),
                    colorU32(e.color), line.c_str(), e.font_px);
    draw_list->PopClipRect();
}

/// \brief Draws a `transport` element: five buttons labelled "-30", "-5", a play triangle while
///   paused (the action a click takes) or two pause bars while playing, "+5", "+30".
void drawTransportElement(PlaybackView const& playback, render::HudRect const& rect,
                          render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    drawSpectatorBackdrop(draw_list, rect, e, colorU32(e.bg), colorU32(e.color));
    std::array<render::HudRect, 5> const buttons = render::transportButtons(rect);
    std::array<char const*, 5> const labels = {"-30", "-5", "", "+5", "+30"};
    float const label_px = std::min(e.font_px, buttons[0].h * 0.5f);
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        drawHudButton(draw_list, buttons[i]);
        if (i != 2) drawCenteredInRect(draw_list, buttons[i], labels[i], label_px);
    }
    render::HudRect const& middle = buttons[2];
    ImVec2 const c(middle.x + middle.w * 0.5f, middle.y + middle.h * 0.5f);
    float const r = middle.h * 0.25f;
    ImU32 const white = IM_COL32(255, 255, 255, 255);
    if (playback.paused) {
        draw_list->AddTriangleFilled(ImVec2(c.x - r * 0.8f, c.y - r),
                                     ImVec2(c.x - r * 0.8f, c.y + r), ImVec2(c.x + r, c.y), white);
    } else {
        float const bar_w = r * 0.55f;
        draw_list->AddRectFilled(ImVec2(c.x - r * 0.8f, c.y - r),
                                 ImVec2(c.x - r * 0.8f + bar_w, c.y + r), white);
        draw_list->AddRectFilled(ImVec2(c.x + r * 0.8f - bar_w, c.y - r),
                                 ImVec2(c.x + r * 0.8f, c.y + r), white);
    }
}

/// \brief Draws a `speed_dial` element (`render::speedDialLayout`): a "-" button, the playback
///   percent ("<n> %", a click resets it) and a "+" button on top, and below them the speed bar:
///   a track with a centre tick at 0 %, the span from 0 % to the current speed filled, and a
///   handle at the current speed.
void drawSpeedDialElement(PlaybackView const& playback, render::HudRect const& rect,
                          render::HudElement const& e) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    drawSpectatorBackdrop(draw_list, rect, e, colorU32(e.bg), colorU32(e.color));
    render::SpeedDialLayout const dial = render::speedDialLayout(rect);
    std::array<render::HudRect, 3> const& parts = dial.buttons;
    drawHudButton(draw_list, parts[0]);
    drawHudButton(draw_list, parts[2]);
    render::HudRect const& bar = dial.bar;
    float const track_h = std::max(2.0f, bar.h * 0.4f);
    float const track_y = bar.y + (bar.h - track_h) * 0.5f;
    ImVec2 const track_min(bar.x, track_y);
    ImVec2 const track_max(bar.x + bar.w, track_y + track_h);
    draw_list->AddRectFilled(track_min, track_max, IM_COL32(40, 40, 40, 200));
    float const zero_x = bar.x + bar.w * 0.5f;
    float const handle_x = dial.handleX(playback.speed_fraction);
    draw_list->AddRectFilled(ImVec2(std::min(zero_x, handle_x), track_y),
                             ImVec2(std::max(zero_x, handle_x), track_y + track_h),
                             IM_COL32(200, 200, 200, 230));
    draw_list->AddRect(track_min, track_max, IM_COL32(200, 200, 200, 255));
    draw_list->AddLine(ImVec2(zero_x, bar.y), ImVec2(zero_x, bar.y + bar.h),
                       IM_COL32(200, 200, 200, 255), 1.0f);
    float const handle_half_w = std::max(3.0f, bar.h * 0.2f);
    draw_list->AddRectFilled(ImVec2(handle_x - handle_half_w, bar.y),
                             ImVec2(handle_x + handle_half_w, bar.y + bar.h),
                             IM_COL32(255, 255, 255, 255), 2.0f);
    float const label_px = std::min(e.font_px, parts[0].h * 0.8f);
    drawCenteredInRect(draw_list, parts[0], "-", label_px);
    drawCenteredInRect(draw_list, parts[2], "+", label_px);
    std::string const percent = std::to_string(playback.percent) + " %";
    drawCenteredInRect(draw_list, parts[1], percent.c_str(), label_px);
}

}  // namespace

bool hudElementSceneGateOk(HudState const& hud_state, render::HudElement const& element) {
    switch (element.type) {
        case render::HudElementType::k_fps:
        case render::HudElementType::k_ping:
            return hud_state.world_hud;
        case render::HudElementType::k_text:
        case render::HudElementType::k_line:
        case render::HudElementType::k_circle:
            return hud_state.aim_hud;
        case render::HudElementType::k_keymap:
            return hud_state.aim_hud || (hud_state.gameplay_hud && hud_state.keymap_followed);
        case render::HudElementType::k_crosshair:
            return hud_state.crosshair_hud;
        case render::HudElementType::k_minimap:
            return hud_state.world_hud && !hud_state.slice_view;
        case render::HudElementType::k_bar:
            return hud_state.gameplay_hud &&
                   hud_state.bar_stat_visible[static_cast<std::size_t>(element.stat)];
        case render::HudElementType::k_voice_timers:
            return hud_state.gameplay_hud || (hud_state.world_hud && hud_state.spectator_layout);
        case render::HudElementType::k_score:
            return (hud_state.gameplay_hud ||
                    (hud_state.world_hud && hud_state.spectator_layout)) &&
                   hud_state.match != nullptr && hud_state.match->show;
        case render::HudElementType::k_compass:
            return hud_state.world_hud && hud_state.has_player_state &&
                   hud_state.compass_yaw_rad.has_value() && hud_state.flags != nullptr &&
                   !hud_state.slice_view;
        case render::HudElementType::k_player_list:
            return hud_state.world_hud && hud_state.spectator_rows != nullptr;
        case render::HudElementType::k_timeline:
        case render::HudElementType::k_transport:
        case render::HudElementType::k_speed_dial:
            return hud_state.world_hud && hud_state.playback != nullptr &&
                   hud_state.playback->active;
        case render::HudElementType::k_queue:
            return hud_state.match != nullptr && hud_state.match->show &&
                   hud_state.match->spectating;
        case render::HudElementType::k_banner:
        case render::HudElementType::k_match_strip:
            return hud_state.match != nullptr && hud_state.match->show;
        case render::HudElementType::k_eventlog:
            // Wider than the rest of the gameplay HUD: a spectator (world_hud, no gameplay_hud)
            // still watches the combat log.
            return hud_state.gameplay_hud || hud_state.world_hud;
        default:
            return hud_state.gameplay_hud;
    }
}

namespace {

/// \brief Whether a `panel` element whose own `group` is non-empty should draw this frame: true
///   when at least one OTHER (non-`panel`) enabled element sharing `group` passes
///   `hudElementSceneGateOk` this frame.
/// \detail Hides a group's backdrop panel (e.g. `status_box`) exactly when every member it backs
///   is itself hidden (e.g. every status bar hidden by `bar_stat_visible`); a group-less panel is
///   never checked here (the caller only calls this for a non-empty `group`).
bool groupHasVisibleMember(HudState const& hud_state, render::HudLayout const& layout,
                           std::string const& group) {
    for (render::HudElement const& other : layout.elements) {
        if (other.type == render::HudElementType::k_panel) continue;
        if (other.group != group) continue;
        if (!other.enabled) continue;
        if (hudElementSceneGateOk(hud_state, other)) return true;
    }
    return false;
}

}  // namespace

void drawOverviewAgentSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px, float scale,
                             suit::SuitType suit, Color team_effect, bool is_viewer,
                             float heading_dx, float heading_dy, float forward_x, float forward_y,
                             bool sparse) {
    render::OverviewSymbolShape const shape = render::overviewSymbolShape(suit, sparse);
    std::vector<render::OverviewScreenPoint> const outline = render::overviewSymbolOutline(
        shape, radius_px, render::OverviewScreenPoint{forward_x, forward_y});
    std::vector<ImVec2> points;
    points.reserve(outline.size());
    for (render::OverviewScreenPoint const& p : outline) {
        points.emplace_back(center.x + p.x, center.y + p.y);
    }
    int const count = static_cast<int>(points.size());
    ImU32 const team_color = colorU32FromPalette(team_effect, 1.0f);
    if (shape == render::OverviewSymbolShape::k_ring) {
        draw_list->AddPolyline(points.data(), count, team_color, ImDrawFlags_Closed,
                               render::k_overview_team_ring_px * scale);
    } else {
        int const grey = static_cast<int>(render::k_overview_agent_fill_luma * 255.0f + 0.5f);
        draw_list->AddConvexPolyFilled(points.data(), count, team_color);
        draw_list->AddPolyline(points.data(), count, IM_COL32(grey, grey, grey, 255),
                               ImDrawFlags_Closed, render::k_overview_symbol_rim_px * scale);
    }
    if (is_viewer) {
        draw_list->AddCircle(center, radius_px + 1.5f * scale, IM_COL32(255, 255, 255, 255), 0,
                             render::k_overview_viewer_ring_px * scale);
        float const tick_len = std::hypot(heading_dx, heading_dy);
        if (tick_len > radius_px) {
            float const rim = radius_px / tick_len;
            draw_list->AddLine(ImVec2(center.x + heading_dx * rim, center.y + heading_dy * rim),
                               ImVec2(center.x + heading_dx, center.y + heading_dy),
                               IM_COL32(255, 255, 255, 255), 1.5f * scale);
        }
    }
}

void drawSkullSymbol(ImDrawList* draw_list, ImVec2 center, float size_px, ImU32 color) {
    float const r = size_px * 0.5f;
    ImVec2 const cranium(center.x, center.y - r * 0.15f);
    float const cranium_r = r * 0.75f;
    draw_list->AddCircleFilled(cranium, cranium_r, color);
    ImU32 const hole = IM_COL32(0, 0, 0, 0) | (color & IM_COL32_A_MASK);
    float const eye_r = cranium_r * 0.28f;
    draw_list->AddCircleFilled(ImVec2(cranium.x - cranium_r * 0.38f, cranium.y + cranium_r * 0.1f),
                               eye_r, hole);
    draw_list->AddCircleFilled(ImVec2(cranium.x + cranium_r * 0.38f, cranium.y + cranium_r * 0.1f),
                               eye_r, hole);
    float const jaw_half_w = cranium_r * 0.55f;
    float const jaw_top = cranium.y + cranium_r * 0.7f;
    draw_list->AddRectFilled(ImVec2(center.x - jaw_half_w, jaw_top),
                             ImVec2(center.x + jaw_half_w, center.y + r), color);
}

void drawMonospaced(ImDrawList* draw_list, ImVec2 top_left, float font_px, std::string_view text,
                    std::size_t cells, ImU32 color) {
    float const cell_w = render::monospaceCellWidth(font_px);
    std::vector<float> const xs = render::monospaceCellXs(top_left.x, cell_w, cells);
    std::size_t const shown = std::min(cells, text.size());
    for (std::size_t i = 0; i < shown; ++i) {
        char const glyph[2] = {text[i], '\0'};
        if (glyph[0] == ' ') continue;
        float const glyph_w = calcTextSizeAt(glyph, font_px).x;
        addTextAt(draw_list, ImVec2(xs[i] + (cell_w - glyph_w) * 0.5f, top_left.y), color, glyph,
                  font_px);
    }
}

void drawOverviewShotSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px, ImU32 color) {
    draw_list->AddCircleFilled(center, radius_px, color);
}

void drawOverviewBlastSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px,
                             weapon::ProjectileType kind, float alpha) {
    draw_list->AddCircle(center, radius_px, colorU32FromPalette(projectileColor(kind), alpha));
}

void drawOverviewFlagSymbol(ImDrawList* draw_list, ImVec2 base, float height_px, float scale,
                            Color team_effect, bool filled, float alpha) {
    render::OverviewFlagSymbol const symbol =
        render::overviewFlagSymbol(render::OverviewScreenPoint{base.x, base.y}, height_px);
    ImVec2 const pole_top(symbol.pole_top.x, symbol.pole_top.y);
    ImVec2 const tip(symbol.pennant[1].x, symbol.pennant[1].y);
    ImVec2 const attach(symbol.pennant[2].x, symbol.pennant[2].y);
    ImU32 const team_col = colorU32FromPalette(team_effect, alpha);
    ImU32 const white_col = IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f + 0.5f));
    float const pole_thickness = 1.5f * scale;
    if (filled) {
        draw_list->AddLine(base, pole_top, white_col, pole_thickness);
        draw_list->AddTriangleFilled(pole_top, tip, attach, team_col);
        draw_list->AddTriangle(pole_top, tip, attach, white_col,
                               render::k_overview_flag_rim_px * scale);
    } else {
        draw_list->AddLine(base, pole_top, team_col, pole_thickness);
        draw_list->AddTriangle(pole_top, tip, attach, team_col, pole_thickness);
    }
}

void drawOverviewStructureSymbol(ImDrawList* draw_list, std::array<ImVec2, 4> const& corners,
                                 LayerRgba fill, LayerRgba rim, float scale) {
    ImU32 const fill_col = colorU32FromSDL(SDL_FColor{fill.r, fill.g, fill.b, fill.a}, fill.a);
    ImU32 const rim_col = colorU32FromSDL(SDL_FColor{rim.r, rim.g, rim.b, rim.a}, rim.a);
    draw_list->AddConvexPolyFilled(corners.data(), static_cast<int>(corners.size()), fill_col);
    draw_list->AddPolyline(corners.data(), static_cast<int>(corners.size()), rim_col,
                           ImDrawFlags_Closed, render::k_overview_structure_outline_px * scale);
}

// The rowFontPx of the first enabled `weapons` element of `layout` sharing `panel`'s own
// (non-empty) `group`, nullopt without one -- the data-driven link a `panel` uses to know it is
// that weapons element's own backdrop, so only a panel actually meant to cover a row stack is
// sized to its drawn rows at that element's scale (the `status` group's panel, or any group-less
// panel, is left at its authored size).
std::optional<float> panelBackdropsAWeaponsElement(render::HudLayout const& layout,
                                                   render::HudElement const& panel) {
    if (panel.group.empty()) return std::nullopt;
    for (render::HudElement const& other : layout.elements) {
        if (other.enabled && other.type == render::HudElementType::k_weapons &&
            other.group == panel.group) {
            return rowFontPx(other);
        }
    }
    return std::nullopt;
}

namespace {

/// \brief Draws `hud_state.follow_announcement` (drawHudLayout's step before the build stamp): the
/// name centred
///   horizontally, its vertical centre at `followAnnouncementCentreY` of the layout (`h / 4`
///   without one), `k_follow_announce_font_scale` times the HUD font, white at its alpha over a
///   1 px black halo. Nothing when unset or at alpha 0.
void drawFollowAnnouncement(HudState const& hud_state, float viewport_w, float viewport_h) {
    if (!hud_state.follow_announcement.has_value()) return;
    FollowAnnouncementView const& announcement = *hud_state.follow_announcement;
    if (announcement.alpha <= 0.0f || announcement.name.empty()) return;
    float const centre_y =
        hud_state.layout != nullptr
            ? render::followAnnouncementCentreY(*hud_state.layout, viewport_w, viewport_h)
            : viewport_h * 0.25f;
    float const font_px = ImGui::GetFontSize() * k_follow_announce_font_scale;
    ImVec2 const size = calcTextSizeAt(announcement.name.c_str(), font_px);
    ImU32 const color = ImGui::ColorConvertFloat4ToU32(
        ImVec4{1.0f, 1.0f, 1.0f, std::clamp(announcement.alpha, 0.0f, 1.0f)});
    addTextWithHalo(ImGui::GetBackgroundDrawList(),
                    ImVec2((viewport_w - size.x) * 0.5f, centre_y - (size.y * 0.5f)), color,
                    announcement.name.c_str(), font_px);
}

/// \brief Draws the build stamp (drawHudLayout's last step): `hud_state.build_stamp`,
///   `hud_state.build_map` and `hud_state.build_note`, line k (1, 2, 3) with its top-left at
///   `buildStampOrigin(hud_state.layout, viewport_w, viewport_h)` moved down by (k - 1) *
///   `k_build_stamp_line_pitch_px`, each only when non-empty (an empty line leaves its slot
///   blank), at `k_build_stamp_font_px`, opaque white with a 1 px black outline.
void drawBuildStamp(HudState const& hud_state, float viewport_w, float viewport_h) {
    if (hud_state.build_stamp.empty() && hud_state.build_map.empty() &&
        hud_state.build_note.empty()) {
        return;
    }
    render::HudPoint const origin =
        render::buildStampOrigin(hud_state.layout, viewport_w, viewport_h);
    ImDrawList* const draw_list = ImGui::GetBackgroundDrawList();
    ImU32 const white = IM_COL32(255, 255, 255, 255);
    std::array<std::string const*, 3> const lines{&hud_state.build_stamp, &hud_state.build_map,
                                                  &hud_state.build_note};
    for (std::size_t slot = 0; slot < lines.size(); ++slot) {
        if (lines[slot]->empty()) continue;
        addTextWithOutline(draw_list,
                           ImVec2(origin.x, origin.y + static_cast<float>(slot) *
                                                           render::k_build_stamp_line_pitch_px),
                           white, lines[slot]->c_str(), render::k_build_stamp_font_px);
    }
}

/// \brief Draws `hud_state.death_prompt`: in its rect, centred horizontally, two key caps
///   (`drawKeycaps`, lit) naming `respawn_key` and `map_key`, each followed by its label
///   ("Respawn", "Spawn select"), and `timer_text` centred under them, all text white over a 1 px
///   black halo. Nothing when unset or not `visible`.
void drawDeathPrompt(HudState const& hud_state) {
    if (!hud_state.death_prompt.has_value() || !hud_state.death_prompt->visible) return;
    DeathPromptView const& prompt = *hud_state.death_prompt;
    constexpr float k_cap_height_fraction = 0.6f;
    constexpr float k_min_cap_px = 24.0f;
    constexpr float k_label_font_scale = 1.25f;
    constexpr float k_cap_label_gap_px = 8.0f;
    constexpr float k_group_gap_px = 28.0f;
    constexpr float k_timer_gap_px = 6.0f;
    constexpr ImU32 k_text_color = IM_COL32(255, 255, 255, 255);
    constexpr ImU32 k_cap_color = IM_COL32(230, 230, 230, 235);
    constexpr char const* k_respawn_label = "Respawn";
    constexpr char const* k_map_label = "Spawn select";
    ImDrawList* const draw_list = ImGui::GetBackgroundDrawList();
    float const cap_px = std::max(k_min_cap_px, prompt.height * k_cap_height_fraction);
    float const label_px = ImGui::GetFontSize() * k_label_font_scale;
    ImVec2 const respawn_size = calcTextSizeAt(k_respawn_label, label_px);
    ImVec2 const map_size = calcTextSizeAt(k_map_label, label_px);
    float const row_width = cap_px + k_cap_label_gap_px + respawn_size.x + k_group_gap_px + cap_px +
                            k_cap_label_gap_px + map_size.x;
    float const row_top = prompt.y;
    float const row_centre_y = row_top + (cap_px * 0.5f);
    float x = prompt.x + ((prompt.width - row_width) * 0.5f);
    auto const draw_group = [&](std::string const& key, char const* label, ImVec2 label_size) {
        render::Keycap const cap{key, "", true, 0, 0};
        render::drawKeycaps(draw_list, ImVec2(x, row_top), cap_px, 0.0f, std::span(&cap, 1), false,
                            k_cap_color);
        x += cap_px + k_cap_label_gap_px;
        addTextWithHalo(draw_list, ImVec2(x, row_centre_y - (label_size.y * 0.5f)), k_text_color,
                        label, label_px);
        x += label_size.x + k_group_gap_px;
    };
    draw_group(prompt.respawn_key, k_respawn_label, respawn_size);
    draw_group(prompt.map_key, k_map_label, map_size);
    if (prompt.timer_text.empty()) return;
    ImVec2 const timer_size = calcTextSizeAt(prompt.timer_text.c_str(), label_px);
    addTextWithHalo(draw_list,
                    ImVec2(prompt.x + ((prompt.width - timer_size.x) * 0.5f),
                           row_top + cap_px + k_timer_gap_px),
                    k_text_color, prompt.timer_text.c_str(), label_px);
}

/// \brief Draws every enabled, gated element of `hud_state.layout` (drawHudLayout's element
///   pass); nothing for a null layout.
void drawHudLayoutElements(HudState const& hud_state, ColorPalette const& palette, float viewport_w,
                           float viewport_h) {
    if (hud_state.layout == nullptr) return;
    for (render::HudElement const& element : hud_state.layout->elements) {
        if (!element.enabled) continue;
        if (element.type == render::HudElementType::k_chat ||
            element.type == render::HudElementType::k_voice_menu) {
            continue;
        }
        if (!hudElementSceneGateOk(hud_state, element)) continue;
        if (element.type == render::HudElementType::k_panel && !element.group.empty() &&
            !groupHasVisibleMember(hud_state, *hud_state.layout, element.group)) {
            continue;
        }
        ImVec2 const content = contentSizeFor(element);
        render::HudRect const rect =
            resolveHudRect(element, viewport_w, viewport_h, content.x, content.y);
        switch (element.type) {
            case render::HudElementType::k_panel:
                if (std::optional<float> const weapons_font_px =
                        panelBackdropsAWeaponsElement(*hud_state.layout, element)) {
                    render::HudRect backdrop = rect;
                    if (hud_state.has_player_state) {
                        backdrop.h = render::weaponsBackdropHeight(weaponsRowCount(hud_state),
                                                                   *weapons_font_px);
                        backdrop.y = rect.y + rect.h - backdrop.h;
                    }
                    if (backdrop.h > 0.0f) drawPanelElement(hud_state, palette, backdrop, element);
                } else {
                    drawPanelElement(hud_state, palette, rect, element);
                }
                break;
            case render::HudElementType::k_bar:
                drawBarElement(hud_state, rect, element);
                break;
            case render::HudElementType::k_weapons:
                drawWeaponsElement(hud_state, rect, element);
                break;
            case render::HudElementType::k_fps:
                drawFpsElement(hud_state, rect, element);
                break;
            case render::HudElementType::k_ping:
                drawPingElement(hud_state, rect, element);
                break;
            case render::HudElementType::k_debug_vectors:
                drawDebugVectorsElement(hud_state, rect, element);
                break;
            case render::HudElementType::k_text:
                drawTextElement(rect, element);
                break;
            case render::HudElementType::k_line:
                drawLineElement(rect, element);
                break;
            case render::HudElementType::k_circle:
                drawCircleElement(rect, element);
                break;
            case render::HudElementType::k_keymap:
                drawKeymapElement(rect, element, hud_state.keys, hud_state.key_labels,
                                  hud_state.slice_view);
                break;
            case render::HudElementType::k_minimap:
                drawMinimapElement(hud_state, palette, rect, element, viewport_w, viewport_h);
                break;
            case render::HudElementType::k_crosshair:
                drawCrosshairElement(hud_state, rect, viewport_w, viewport_h);
                break;
            case render::HudElementType::k_score:
                drawScoreElement(hud_state, palette, rect, element);
                break;
            case render::HudElementType::k_compass:
                drawCompassElement(hud_state, palette, rect, element);
                break;
            case render::HudElementType::k_announce:
                drawAnnounceElement(hud_state, rect, element, viewport_w, viewport_h);
                break;
            case render::HudElementType::k_eventlog:
                drawEventLogElement(hud_state, palette, rect, element);
                break;
            case render::HudElementType::k_player_list:
                drawPlayerListElement(hud_state, palette, rect, element);
                break;
            case render::HudElementType::k_timeline:
                drawTimelineElement(*hud_state.playback, rect, element);
                break;
            case render::HudElementType::k_transport:
                drawTransportElement(*hud_state.playback, rect, element);
                break;
            case render::HudElementType::k_speed_dial:
                drawSpeedDialElement(*hud_state.playback, rect, element);
                break;
            case render::HudElementType::k_voice_timers:
                drawVoiceTimersElement(hud_state, palette, rect, element);
                break;
            case render::HudElementType::k_chat:
            case render::HudElementType::k_voice_menu:
                break;
            case render::HudElementType::k_queue:
                drawQueueElement(*hud_state.match, rect, element);
                break;
            case render::HudElementType::k_banner:
                render::drawMatchBanner(*hud_state.match, rect.x, rect.y, element.font_px);
                break;
            case render::HudElementType::k_match_strip:
                render::drawMatchStrip(*hud_state.match, rect.x, rect.y);
                break;
        }
    }
}

}  // namespace

void drawHudLayout(HudState const& hud_state, ColorPalette const& palette, float viewport_w,
                   float viewport_h) {
    drawHudLayoutElements(hud_state, palette, viewport_w, viewport_h);
    drawDeathPrompt(hud_state);
    drawFollowAnnouncement(hud_state, viewport_w, viewport_h);
    drawBuildStamp(hud_state, viewport_w, viewport_h);
}

}  // namespace unbound
