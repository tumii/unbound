#include "src/unbound/render/hud.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string_view>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"

namespace unbound {

namespace {

// Runtime-SuitType bridges, same call-site-dispatch pattern as
// main.cpp/renderer.cpp: suit.hpp deliberately doesn't export these, so
// each app-layer file keeps its own small local copy.
std::int32_t armorMaxForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::armorMax();
        case SuitType::k_medium:
            return MediumSuit::armorMax();
        case SuitType::k_heavy:
            return HeavySuit::armorMax();
    }
    return LightSuit::armorMax();
}

std::int32_t energyMaxForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::energyMax();
        case SuitType::k_medium:
            return MediumSuit::energyMax();
        case SuitType::k_heavy:
            return HeavySuit::energyMax();
    }
    return LightSuit::energyMax();
}

std::string_view nameForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::name();
        case SuitType::k_medium:
            return MediumSuit::name();
        case SuitType::k_heavy:
            return HeavySuit::name();
    }
    return LightSuit::name();
}

// HUD-only color per weapon, keyed by the physical projectile it fires (weapon_table.hpp's
// WeaponSpec::kind) -- evoking (not reusing) colorForProjectileKind's tracer/explosion colors
// (render/visuals.hpp) so a weapon's reload bar reads as roughly the same "color" as its
// projectile. Deliberately not moved to the shared visuals header: checked byte-for-byte against
// colorForProjectileKind and these are a HUD-legibility retune, not the same data -- e.g. mortar
// green is (60,200,80) here vs (64,204,89) there.
ImU32 weaponHudColor(WeaponType weapon_type) {
    switch (weaponSpec(weapon_type).kind) {
        case ProjectileKind::k_test_ball:
            return IM_COL32(220, 40, 40, 255);  // red, matches the TestBall tracer
        case ProjectileKind::k_chaingun_round:
            return IM_COL32(255, 230, 50, 255);  // yellow
        case ProjectileKind::k_disc:
            return IM_COL32(50, 100, 255, 255);  // blue
        case ProjectileKind::k_grenade:
            return IM_COL32(255, 140, 25, 255);  // orange
        case ProjectileKind::k_mortar:
            return IM_COL32(60, 200, 80, 255);  // green
    }
    return IM_COL32(220, 40, 40, 255);
}

}  // namespace

void drawPlayerDebugPanel(HudState const& hud_state) {
    PlayerState const& snapshot = hud_state.snapshot;

    ImGui::Begin("Player Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    if (ImGui::BeginTabBar("PlayerDebugTabs")) {
        if (ImGui::BeginTabItem("Player")) {
            if (!hud_state.has_player_state) {
                ImGui::TextUnformatted("spectating: free fly");
            } else {
                // "position: " and "velocity: " are both 10 characters, and
                // each value field is a fixed width -- with the default
                // (monospace) ImGui font, this keeps the x/y/z columns lined
                // up between the two rows.
                ImGui::Text("position: x=%7lld y=%7lld z=%7lld mm",
                            static_cast<long long>(snapshot.position.x.numerical_value_in(mm)),
                            static_cast<long long>(snapshot.position.y.numerical_value_in(mm)),
                            static_cast<long long>(snapshot.position.z.numerical_value_in(mm)));
                ImGui::Text("velocity: x=%7lld y=%7lld z=%7lld mm/s",
                            static_cast<long long>(snapshot.velocity.x.numerical_value_in(mm / s)),
                            static_cast<long long>(snapshot.velocity.y.numerical_value_in(mm / s)),
                            static_cast<long long>(snapshot.velocity.z.numerical_value_in(mm / s)));
                ImGui::Text("grounded=%d jetting=%d", snapshot.grounded, snapshot.jetting);
                std::string_view const current_weapon_name = weaponName(currentWeapon(snapshot));
                ImGui::Text("weapon: %.*s", static_cast<int>(current_weapon_name.size()),
                            current_weapon_name.data());
            }
            if (hud_state.app_mode == AppMode::k_birds_eye_select_spawn) {
                ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click a spawn point on the map.");
            } else if (hud_state.app_mode == AppMode::k_birds_eye_select_direction) {
                ImGui::TextColored(ImVec4(1, 1, 0, 1), "Click to set the slice direction.");
            }
            if (hud_state.app_mode != AppMode::k_playing &&
                hud_state.app_mode != AppMode::k_connecting) {
                std::string_view const pending_suit_name =
                    nameForSuitType(hud_state.pending_suit_type);
                ImGui::TextColored(
                    ImVec4(1, 1, 0, 1), "Press 1-9 for a loadout, N to edit (current suit: %.*s)",
                    static_cast<int>(pending_suit_name.size()), pending_suit_name.data());
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Timing")) {
            ImGui::Text("render fps: %.1f (physics fixed at 100 Hz)", hud_state.fps);
            if (hud_state.ping.available) {
                ImGui::Text("ping: %.0f ms", hud_state.ping.rtt_ms);
            } else {
                ImGui::Text("ping: local");
            }
            ImGui::Text("projectiles: %d", hud_state.projectile_count);
            // Fixed-width label + fixed-width right-justified value: the
            // "us" suffix stays at the same column regardless of how many
            // digits the value grows to (up to 6 -- 999999us is far
            // beyond any tick time worth still aligning for).
            ImGui::Text("%-18s%6lld us",
                        "ego step:", static_cast<long long>(hud_state.timing.ego_step_us));
            ImGui::Text("%-18s%6lld us", "projectiles step:",
                        static_cast<long long>(hud_state.timing.projectiles_step_us));
            ImGui::Text("%-18s%6lld us", "collisions:",
                        static_cast<long long>(hud_state.timing.collision_resolve_us));
            ImGui::Text("%-18s%6lld us",
                        "total:", static_cast<long long>(hud_state.timing.total_us));
            constexpr double k_tick_budget_warn_fraction = 0.5;
            constexpr std::int64_t k_tick_budget_warn_us = static_cast<std::int64_t>(
                k_physics_tick.numerical_value_in(s) * 1'000'000.0 * k_tick_budget_warn_fraction);
            if (hud_state.timing.total_us > k_tick_budget_warn_us) {
                ImGui::TextColored(ImVec4(1, 0.4f, 0.2f, 1),
                                   "warning: over %.0f%% of the 10ms tick budget",
                                   k_tick_budget_warn_fraction * 100.0);
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Controls")) {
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

void drawPingOverlay(HudState const& hud_state) {
    char text[16];
    if (hud_state.ping.available) {
        // Fixed 3-digit width, clamped, so the corner text never reflows.
        double const clamped_ms = std::clamp(hud_state.ping.rtt_ms, 0.0, 999.0);
        std::snprintf(text, sizeof(text), "%3.0f ms", clamped_ms);
    } else {
        std::snprintf(text, sizeof(text), "--- ms");
    }
    ImGui::GetForegroundDrawList()->AddText(
        ImVec2(render::k_hud_corner_margin_px, render::k_hud_corner_margin_px),
        IM_COL32(255, 255, 255, 255), text);
}

void drawFpsOverlay(HudState const& hud_state) {
    char text[16];
    std::snprintf(text, sizeof(text), "%3.0f fps", std::clamp(hud_state.fps, 0.0, 999.0));
    // Green/white while hitting the cap; yellow once below 95% of it, red once
    // below half -- the -5% band keeps a vsync-jitter frame from flickering it.
    ImU32 color = IM_COL32(255, 255, 255, 255);
    if (hud_state.max_fps > 0.0) {
        double const frac = hud_state.fps / hud_state.max_fps;
        if (frac < 0.5) {
            color = IM_COL32(235, 60, 40, 255);
        } else if (frac < 0.95) {
            color = IM_COL32(240, 210, 60, 255);
        }
    }
    float const y = render::k_hud_corner_margin_px + ImGui::GetTextLineHeightWithSpacing();
    ImGui::GetForegroundDrawList()->AddText(ImVec2(render::k_hud_corner_margin_px, y), color, text);
}

void drawStatusBars(HudState const& hud_state, int window_width, int window_height) {
    if (!hud_state.has_player_state) return;
    (void)window_width;
    PlayerState const& snapshot = hud_state.snapshot;

    // Bottom-left pivot overlay (same approach as the Speed gauge), not a
    // hand-computed content height -- see drawWeaponHud's comment for why
    // that estimate is fragile. Three stacked bars (shield/armor/energy),
    // each with its value right-aligned *inside* the bar.
    constexpr float k_status_bar_width = 220.0f;
    constexpr float k_status_bar_height = 18.0f;
    constexpr float k_status_bar_spacing = 6.0f;
    constexpr float k_status_margin = 24.0f;
    constexpr float k_status_value_padding = 6.0f;
    ImGui::SetNextWindowPos(
        ImVec2(k_status_margin, static_cast<float>(window_height) - k_status_margin),
        ImGuiCond_Always, ImVec2(0.0f, 1.0f));  // pivot: bottom-left corner
    ImGui::SetNextWindowBgAlpha(k_hud_panel_bg_alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("Status", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize);
    ImDrawList* status_draw_list = ImGui::GetWindowDrawList();

    auto const draw_bar = [&](char const* title, std::int32_t value, std::int32_t max_value,
                              ImU32 fill_color) {
        ImGui::Text("%s", title);
        ImVec2 const origin = ImGui::GetCursorScreenPos();
        ImVec2 const end{origin.x + k_status_bar_width, origin.y + k_status_bar_height};
        float const fraction =
            max_value > 0 ? static_cast<float>(value) / static_cast<float>(max_value) : 0.0f;
        status_draw_list->AddRectFilled(origin, end, IM_COL32(40, 40, 40, 200));
        status_draw_list->AddRectFilled(
            origin, ImVec2(origin.x + k_status_bar_width * fraction, end.y), fill_color);
        status_draw_list->AddRect(origin, end, IM_COL32(200, 200, 200, 255));

        char value_text[32];
        std::snprintf(value_text, sizeof(value_text), "%d / %d", value, max_value);
        ImVec2 const value_size = ImGui::CalcTextSize(value_text);
        ImVec2 const value_pos{end.x - value_size.x - k_status_value_padding,
                               origin.y + (k_status_bar_height - value_size.y) * 0.5f};
        status_draw_list->AddText(value_pos, IM_COL32(255, 255, 255, 255), value_text);

        ImGui::Dummy(ImVec2(k_status_bar_width, k_status_bar_height));
    };

    // Shield is a true global (k_shield_max_hitpoints, constants.hpp),
    // not suit-dependent the way armor/energy are -- so no
    // shieldMaxForSuitType lookup is needed here.
    draw_bar("Shield", snapshot.shield, k_shield_max_hitpoints, IM_COL32(120, 220, 255, 255));
    ImGui::Dummy(ImVec2(k_status_bar_width, k_status_bar_spacing));
    draw_bar("Armor", snapshot.armor, armorMaxForSuitType(snapshot.suit_type),
             IM_COL32(50, 230, 90, 255));
    ImGui::Dummy(ImVec2(k_status_bar_width, k_status_bar_spacing));
    draw_bar("Energy", snapshot.energy, energyMaxForSuitType(snapshot.suit_type),
             IM_COL32(40, 150, 255, 255));

    ImGui::End();
    ImGui::PopStyleVar();
}

void drawSpeedGauge(HudState const& hud_state, int window_width, int window_height) {
    if (!hud_state.has_player_state) return;
    PlayerState const& snapshot = hud_state.snapshot;
    double const vx = static_cast<double>(snapshot.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(snapshot.velocity.y.numerical_value_in(mm / s));
    double const vz = static_cast<double>(snapshot.velocity.z.numerical_value_in(mm / s));
    double const speed_m_s = std::sqrt(vx * vx + vy * vy + vz * vz) / 1000.0;

    // Fixed-position overlay (not a free-floating debug window): pinned to
    // the right edge via a pivot, vertically centered, no title bar/border/
    // resize/move, so it reads as part of the HUD. The "Speed" label is
    // wider than the (narrow, 28px) bar, so both are right-aligned within
    // the auto-sized window -- their right edges coincide.
    constexpr float k_speed_bar_width = 28.0f;
    constexpr float k_speed_bar_height = 200.0f;
    constexpr float k_speed_bar_margin_right = 24.0f;
    constexpr char k_speed_label[] = "Speed";
    constexpr float k_speed_value_bottom_padding = 4.0f;
    ImVec2 const label_size = ImGui::CalcTextSize(k_speed_label);
    float const content_width = std::max(label_size.x, k_speed_bar_width);

    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(window_width) - k_speed_bar_margin_right,
                                   static_cast<float>(window_height) * 0.5f),
                            ImGuiCond_Always,
                            ImVec2(1.0f, 0.5f));  // pivot: right edge, vertically centered
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    // NoBackground: the gauge draws its own bar background via the draw
    // list below, so the window itself needs no fill -- just the label +
    // bar readable straight over the 3D view.
    ImGui::Begin("Speed", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoBackground);
    float const content_start_x = ImGui::GetCursorPosX();

    ImGui::SetCursorPosX(content_start_x + content_width - label_size.x);
    ImGui::Text("%s", k_speed_label);

    // The bar's fill fraction is scaled in kph (max 360); the value
    // drawn inside it is also kph, as an integer (no decimal point).
    constexpr double k_speed_bar_max_kph = 360.0;
    double const speed_kph = speed_m_s * 3.6;
    float const speed_fraction =
        static_cast<float>(std::clamp(speed_kph / k_speed_bar_max_kph, 0.0, 1.0));

    ImGui::SetCursorPosX(content_start_x + content_width - k_speed_bar_width);
    ImVec2 const bar_origin = ImGui::GetCursorScreenPos();
    ImVec2 const bar_end{bar_origin.x + k_speed_bar_width, bar_origin.y + k_speed_bar_height};
    ImDrawList* speed_draw_list = ImGui::GetWindowDrawList();
    speed_draw_list->AddRectFilled(bar_origin, bar_end, IM_COL32(40, 40, 40, 200));
    float const fill_height = k_speed_bar_height * speed_fraction;
    speed_draw_list->AddRectFilled(ImVec2(bar_origin.x, bar_end.y - fill_height), bar_end,
                                   IM_COL32(80, 180, 255, 255));
    speed_draw_list->AddRect(bar_origin, bar_end, IM_COL32(200, 200, 200, 255));

    char value_text[16];
    std::snprintf(value_text, sizeof(value_text), "%d", static_cast<int>(std::llround(speed_kph)));
    ImVec2 const value_size = ImGui::CalcTextSize(value_text);
    ImVec2 const value_pos{bar_origin.x + (k_speed_bar_width - value_size.x) * 0.5f,
                           bar_end.y - value_size.y - k_speed_value_bottom_padding};
    speed_draw_list->AddText(value_pos, IM_COL32(255, 255, 255, 255), value_text);

    ImGui::Dummy(ImVec2(k_speed_bar_width, k_speed_bar_height));
    ImGui::End();
    ImGui::PopStyleVar();
}

void drawWeaponHud(HudState const& hud_state, int window_width, int window_height) {
    if (!hud_state.has_player_state) return;
    PlayerState const& snapshot = hud_state.snapshot;

    // The rows to draw: every occupied inventory slot, in slot order -- what's actually equipped
    // reads from the player's own state (the one source of truth), never a suit-capacity guess.
    std::array<std::uint8_t, k_inventory_slot_count> occupied_slots{};
    std::size_t occupied_count = 0;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (snapshot.weapons[i] != WeaponType::k_none) {
            occupied_slots[occupied_count++] = static_cast<std::uint8_t>(i);
        }
    }

    // Bottom-right overlay: one row per occupied inventory slot, each showing its name
    // (right-aligned) above a horizontal reload bar that fills from empty (just fired) to full
    // (ready), plus one fixed extra row for the arm (never a selectable slot, so it is drawn
    // after every occupied slot rather than folded into occupied_slots above). The equipped
    // slot's row gets a highlighted border and a brighter name; the arm row never does.
    constexpr float k_weapon_hud_width = 200.0f;
    constexpr float k_weapon_hud_bar_height = 12.0f;
    constexpr float k_weapon_hud_row_spacing = 6.0f;
    constexpr float k_weapon_hud_margin = 24.0f;
    // Anchored via a pivot from the bottom-right corner (like Status's
    // bottom-left pivot), not a hand-computed content height -- a height
    // estimate would need to replicate ImGui's own per-item trailing
    // spacing exactly. AlwaysAutoResize handles the row count varying with
    // the equipped loadout (however many slots are occupied).
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(window_width) - k_weapon_hud_margin,
                                   static_cast<float>(window_height) - k_weapon_hud_margin),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));  // pivot: bottom-right corner
    ImGui::SetNextWindowBgAlpha(k_hud_panel_bg_alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("WeaponHud", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize);
    ImDrawList* weapon_hud_draw_list = ImGui::GetWindowDrawList();

    // One row: name (right-aligned) above a reload bar filled to `fill_fraction` in `bar_color`,
    // an outlined border around the whole row when `is_active`. Shared by the occupied inventory
    // slots and the fixed arm row below, which never passes is_active = true.
    auto const draw_weapon_row = [&](std::string_view name, bool is_active, float fill_fraction,
                                     ImU32 bar_color) {
        ImVec2 const row_top_left = ImGui::GetCursorScreenPos();
        float const name_width = ImGui::CalcTextSize(name.data(), name.data() + name.size()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + k_weapon_hud_width - name_width);
        ImGui::TextColored(
            is_active ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.65f, 0.65f, 0.65f, 1.0f), "%.*s",
            static_cast<int>(name.size()), name.data());

        ImVec2 const weapon_bar_origin = ImGui::GetCursorScreenPos();
        ImVec2 const weapon_bar_end{weapon_bar_origin.x + k_weapon_hud_width,
                                    weapon_bar_origin.y + k_weapon_hud_bar_height};
        weapon_hud_draw_list->AddRectFilled(weapon_bar_origin, weapon_bar_end,
                                            IM_COL32(40, 40, 40, 200));
        weapon_hud_draw_list->AddRectFilled(
            weapon_bar_origin,
            ImVec2(weapon_bar_origin.x + k_weapon_hud_width * fill_fraction, weapon_bar_end.y),
            bar_color);
        weapon_hud_draw_list->AddRect(weapon_bar_origin, weapon_bar_end,
                                      IM_COL32(200, 200, 200, 255));
        ImGui::Dummy(ImVec2(k_weapon_hud_width, k_weapon_hud_bar_height));

        if (is_active) {
            ImVec2 const highlight_min{row_top_left.x - 4.0f, row_top_left.y - 3.0f};
            ImVec2 const highlight_max{weapon_bar_end.x + 4.0f, weapon_bar_end.y + 3.0f};
            weapon_hud_draw_list->AddRect(highlight_min, highlight_max, bar_color, 0.0f, 0, 2.0f);
        }
    };

    for (std::size_t i = 0; i < occupied_count; ++i) {
        std::uint8_t const slot = occupied_slots[i];
        WeaponType const weapon_type = snapshot.weapons[slot];
        bool const is_active = slot == snapshot.current_slot;
        std::int64_t const cooldown = toNanos(weaponSpec(weapon_type).fire_cooldown);
        std::int64_t const remaining = toNanos(snapshot.slot_cooldown_remaining[slot]);
        float const reload_fraction =
            cooldown > 0 ? 1.0f - static_cast<float>(remaining) / static_cast<float>(cooldown)
                         : 1.0f;
        draw_weapon_row(weaponName(weapon_type), is_active, reload_fraction,
                        weaponHudColor(weapon_type));
        ImGui::Dummy(ImVec2(k_weapon_hud_width, k_weapon_hud_row_spacing));
    }

    // The arm: a fixed extra row after every occupied slot, never selectable (no highlight, no
    // key). While charging (arm_charge_ns > 0) the bar fills with charge progress toward
    // k_arm_spinup_ns; once launched (arm_charge_ns back at 0) it instead drains
    // arm_cooldown_remaining like a slot's reload bar, reading ready once both are 0.
    float arm_fill_fraction;
    std::int64_t const arm_charge = toNanos(snapshot.arm_charge_ns);
    if (arm_charge > 0) {
        std::int64_t const spinup = toNanos(k_arm_spinup_ns);
        arm_fill_fraction =
            spinup > 0 ? static_cast<float>(arm_charge) / static_cast<float>(spinup) : 1.0f;
    } else {
        std::int64_t const cooldown = toNanos(weaponSpec(WeaponType::k_arm_throw).fire_cooldown);
        std::int64_t const remaining = toNanos(snapshot.arm_cooldown_remaining);
        arm_fill_fraction =
            cooldown > 0 ? 1.0f - static_cast<float>(remaining) / static_cast<float>(cooldown)
                         : 1.0f;
    }
    draw_weapon_row(armItemName(snapshot.arm_item), false, arm_fill_fraction,
                    weaponHudColor(WeaponType::k_arm_throw));

    ImGui::End();
    ImGui::PopStyleVar();
}

}  // namespace unbound
