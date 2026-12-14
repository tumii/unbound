/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/spectator_hud_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace unbound::render {

namespace {

/// \brief Whether (x, y) lies in `r`: x in [r.x, r.x + r.w) and y in [r.y, r.y + r.h).
bool contains(HudRect const& r, float x, float y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/// \brief The `k_follow` of the laid-out row of `e` containing (x, y); nullopt when
///   `hud_state.spectator_rows` is null or no row contains the point.
std::optional<SpectatorHudAction> playerListHit(HudElement const& e, HudRect const& rect,
                                                HudState const& hud_state, float x, float y) {
    if (hud_state.spectator_rows == nullptr) return std::nullopt;
    std::vector<SpectatorRow> const rows =
        shownListRows(*hud_state.spectator_rows, e.team, playerListCapacity(rect, e.font_px));
    std::vector<RowLayout> const layouts = playerListRows(rect, e.font_px, rows.size());
    for (std::size_t i = 0; i < layouts.size(); ++i) {
        if (contains(layouts[i].row, x, y)) {
            return SpectatorHudAction{SpectatorHudActionKind::k_follow, rows[i].agent_id, 0};
        }
    }
    return std::nullopt;
}

/// \brief `start_ns + llround(timelineLayout(rect, 0).fractionAt(x) * (end_ns - start_ns))`.
std::int64_t seekAt(HudRect const& rect, PlaybackView const& playback, float x) {
    double const fraction = timelineLayout(rect, 0.0).fractionAt(x);
    double const span = static_cast<double>(playback.end_ns - playback.start_ns);
    return playback.start_ns + std::llround(fraction * span);
}

/// \brief The timeline/transport/speed-dial action of `e` at (x, y) (see spectatorHudHit);
///   nullopt for any other type or a point on no part.
std::optional<SpectatorHudAction> playbackHit(HudElement const& e, HudRect const& rect,
                                              PlaybackView const& playback, float x, float y) {
    switch (e.type) {
        case HudElementType::k_timeline: {
            if (!contains(rect, x, y)) return std::nullopt;
            return SpectatorHudAction{SpectatorHudActionKind::k_seek, 0, seekAt(rect, playback, x)};
        }
        case HudElementType::k_transport: {
            std::array<HudRect, 5> const buttons = transportButtons(rect);
            for (std::size_t i = 0; i < buttons.size(); ++i) {
                if (!contains(buttons[i], x, y)) continue;
                if (k_transport_jump_ns[i] == 0) {
                    return SpectatorHudAction{SpectatorHudActionKind::k_toggle_pause, 0, 0};
                }
                return SpectatorHudAction{SpectatorHudActionKind::k_jump_by, 0,
                                          k_transport_jump_ns[i]};
            }
            return std::nullopt;
        }
        case HudElementType::k_speed_dial: {
            SpeedDialLayout const dial = speedDialLayout(rect);
            std::array<HudRect, 3> const& parts = dial.buttons;
            if (contains(parts[0], x, y)) {
                return SpectatorHudAction{SpectatorHudActionKind::k_slower, 0, 0};
            }
            if (contains(parts[1], x, y)) {
                return SpectatorHudAction{SpectatorHudActionKind::k_reset_speed, 0, 0};
            }
            if (contains(parts[2], x, y)) {
                return SpectatorHudAction{SpectatorHudActionKind::k_faster, 0, 0};
            }
            if (contains(dial.bar, x, y)) {
                SpectatorHudAction action{SpectatorHudActionKind::k_set_speed, 0, 0};
                action.fraction = dial.fractionAt(x);
                return action;
            }
            return std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

}  // namespace

std::int64_t timelineSeekNs(HudElement const& e, PlaybackView const& playback, int w, int h,
                            float x) {
    return seekAt(resolveHudRect(e, static_cast<float>(w), static_cast<float>(h), 0.0f, 0.0f),
                  playback, x);
}

std::vector<float> monospaceCellXs(float x, float cell_w, std::size_t cells) {
    std::vector<float> xs;
    xs.reserve(cells);
    for (std::size_t i = 0; i < cells; ++i) xs.push_back(x + static_cast<float>(i) * cell_w);
    return xs;
}

std::string spectatorSpeedText(double speed_mm_s, SpeedUnit unit) {
    long const value = std::clamp(std::lround(speedInUnit(speed_mm_s, unit)), 0L, 999L);
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%3ld", value);
    return std::string(buf);
}

std::string playbackClockText(std::int64_t duration_ns) {
    std::int64_t const total_s = std::max<std::int64_t>(duration_ns, 0) / 1'000'000'000;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld:%02lld", static_cast<long long>(total_s / 60),
                  static_cast<long long>(total_s % 60));
    return std::string(buf);
}

std::vector<RowLayout> playerListRows(HudRect const& rect, float font_px, std::size_t row_count) {
    std::vector<RowLayout> rows;
    float const row_h = font_px * k_player_row_height_em;
    if (row_h <= 0.0f) return rows;
    float const gap = 0.2f * row_h;
    float const cell_w = monospaceCellWidth(font_px);
    float const bars_w = 0.2f * rect.w;
    float const weapon_w = static_cast<float>(k_weapon_badge_cells) * cell_w;
    float const speed_w = static_cast<float>(k_speed_cells) * cell_w;
    float const badge_speed_gap = std::max(gap, cell_w);
    float const fixed_w =
        row_h + bars_w + weapon_w + speed_w + row_h + 4.0f * gap + badge_speed_gap;
    float const name_w = std::max(0.0f, rect.w - fixed_w);
    float const bar_h = 0.2f * row_h;
    float const bar_gap = 0.1f * row_h;
    float const stack_top_offset = (row_h - (3.0f * bar_h + 2.0f * bar_gap)) / 2.0f;
    float const bottom = rect.y + rect.h;
    for (std::size_t i = 0; i < row_count; ++i) {
        float const y = rect.y + static_cast<float>(i + 1) * row_h;
        if (y + row_h > bottom) break;
        RowLayout r;
        r.row = HudRect{rect.x, y, rect.w, row_h};
        float cursor = rect.x;
        r.suit = HudRect{cursor, y, row_h, row_h};
        cursor += row_h + gap;
        r.name = HudRect{cursor, y, name_w, row_h};
        cursor += name_w + gap;
        float const stack_y = y + stack_top_offset;
        r.health = HudRect{cursor, stack_y, bars_w, bar_h};
        r.shield = HudRect{cursor, stack_y + bar_h + bar_gap, bars_w, bar_h};
        r.energy = HudRect{cursor, stack_y + 2.0f * (bar_h + bar_gap), bars_w, bar_h};
        cursor += bars_w + gap;
        r.weapon = HudRect{cursor, y, weapon_w, row_h};
        cursor += weapon_w + badge_speed_gap;
        r.speed = HudRect{cursor, y, speed_w, row_h};
        cursor += speed_w + gap;
        r.status = HudRect{cursor, y, row_h, row_h};
        rows.push_back(r);
    }
    return rows;
}

double TimelineLayout::fractionAt(float x) const {
    if (bar.w <= 0.0f) return 0.0;
    return std::clamp(static_cast<double>(x - bar.x) / static_cast<double>(bar.w), 0.0, 1.0);
}

TimelineLayout timelineLayout(HudRect const& rect, double fraction) {
    double const clamped = std::isnan(fraction) ? 0.0 : std::clamp(fraction, 0.0, 1.0);
    TimelineLayout layout;
    layout.bar = HudRect{rect.x, rect.y + rect.h / 3.0f, rect.w, rect.h / 3.0f};
    layout.handle_x = layout.bar.x + static_cast<float>(clamped) * layout.bar.w;
    return layout;
}

HudPoint timelineLabelOrigin(float marker_x, float label_w, float label_h, HudRect const& rect,
                             float display_w, float display_h) {
    float const x =
        std::clamp(marker_x - label_w * 0.5f, 0.0f, std::max(0.0f, display_w - label_w));
    float const above = rect.y - k_timeline_label_gap_px - label_h;
    float const y = above >= 0.0f ? above : rect.y + rect.h + k_timeline_label_gap_px;
    return HudPoint{.x = x, .y = std::clamp(y, 0.0f, std::max(0.0f, display_h - label_h))};
}

std::array<HudRect, 5> transportButtons(HudRect const& rect) {
    float const side = std::min(rect.h, rect.w / 5.0f);
    float const x0 = rect.x + (rect.w - 5.0f * side) / 2.0f;
    float const y0 = rect.y + (rect.h - side) / 2.0f;
    std::array<HudRect, 5> buttons{};
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        buttons[i] = HudRect{x0 + static_cast<float>(i) * side, y0, side, side};
    }
    return buttons;
}

std::array<HudRect, 3> speedDialParts(HudRect const& rect) {
    float const side = rect.h;
    float const label_w = std::max(0.0f, rect.w - 2.0f * side);
    return {HudRect{rect.x, rect.y, side, side}, HudRect{rect.x + side, rect.y, label_w, side},
            HudRect{rect.x + rect.w - side, rect.y, side, side}};
}

double SpeedDialLayout::fractionAt(float x) const {
    if (bar.w <= 0.0f) return 0.0;
    return std::clamp(static_cast<double>(x - bar.x) / static_cast<double>(bar.w), 0.0, 1.0);
}

float SpeedDialLayout::handleX(double fraction) const {
    double const f = std::isnan(fraction) ? 0.0 : std::clamp(fraction, 0.0, 1.0);
    return bar.x + static_cast<float>(f) * bar.w;
}

SpeedDialLayout speedDialLayout(HudRect const& rect) {
    float const row_h = rect.h * k_speed_dial_row_share;
    SpeedDialLayout layout;
    layout.buttons = speedDialParts(HudRect{rect.x, rect.y, rect.w, row_h});
    layout.bar = HudRect{rect.x, rect.y + row_h, rect.w, rect.h - row_h};
    return layout;
}

double speedBarFraction(HudElement const& e, int w, int h, float x) {
    return speedDialLayout(
               resolveHudRect(e, static_cast<float>(w), static_cast<float>(h), 0.0f, 0.0f))
        .fractionAt(x);
}

std::size_t playerListCapacity(HudRect const& rect, float font_px) {
    float const row_h = font_px * k_player_row_height_em;
    if (row_h <= 0.0f || rect.h < 2.0f * row_h) return 0;
    return static_cast<std::size_t>(std::floor(rect.h / row_h)) - 1;
}

std::vector<SpectatorRow> shownListRows(std::vector<SpectatorRow> const& rows, std::uint8_t team,
                                        std::size_t capacity) {
    std::vector<SpectatorRow> listed = rowsForTeam(rows, team);
    if (listed.size() <= capacity) return listed;
    auto const followed = std::ranges::find_if(listed, &SpectatorRow::followed);
    bool const followed_hidden =
        followed != listed.end() &&
        static_cast<std::size_t>(std::distance(listed.begin(), followed)) >= capacity;
    SpectatorRow const followed_row = followed_hidden ? *followed : SpectatorRow{};
    listed.resize(capacity);
    if (followed_hidden && capacity > 0) listed.back() = followed_row;
    return listed;
}

HudLayout teamlessSpectatorLayout(HudLayout const& layout) {
    HudLayout result = layout;
    HudElement* promoted = nullptr;
    for (HudElement& e : result.elements) {
        if (e.type != HudElementType::k_player_list) {
            continue;
        }
        if (e.enabled) {
            promoted = &e;
        }
    }
    if (promoted == nullptr) {
        return result;
    }
    for (HudElement& e : result.elements) {
        if (e.type == HudElementType::k_player_list && &e != promoted) {
            e.enabled = false;
        }
    }
    promoted->team = 0;
    promoted->team_bg = false;
    promoted->team_border = false;
    return result;
}

std::vector<SpectatorRow> rowsForTeam(std::vector<SpectatorRow> const& rows, std::uint8_t team) {
    std::vector<SpectatorRow> out;
    std::ranges::copy_if(rows, std::back_inserter(out),
                         [team](SpectatorRow const& r) { return team == 0 || r.team == team; });
    return out;
}

std::optional<SpectatorHudAction> spectatorHudHit(HudLayout const& layout,
                                                  HudState const& hud_state, int w, int h, float x,
                                                  float y) {
    bool const playback_live = hud_state.playback != nullptr && hud_state.playback->active;
    for (auto it = layout.elements.rbegin(); it != layout.elements.rend(); ++it) {
        HudElement const& e = *it;
        if (!e.enabled) continue;
        bool const is_list = e.type == HudElementType::k_player_list;
        bool const is_playback = e.type == HudElementType::k_timeline ||
                                 e.type == HudElementType::k_transport ||
                                 e.type == HudElementType::k_speed_dial;
        if (!is_list && !is_playback) continue;
        if (is_playback && !playback_live) continue;
        HudRect const rect =
            resolveHudRect(e, static_cast<float>(w), static_cast<float>(h), 0.0f, 0.0f);
        std::optional<SpectatorHudAction> const hit =
            is_list ? playerListHit(e, rect, hud_state, x, y)
                    : playbackHit(e, rect, *hud_state.playback, x, y);
        if (hit.has_value()) {
            SpectatorHudAction action = *hit;
            action.element_index =
                static_cast<std::size_t>(std::distance(it, layout.elements.rend()) - 1);
            return action;
        }
    }
    return std::nullopt;
}

}  // namespace unbound::render
