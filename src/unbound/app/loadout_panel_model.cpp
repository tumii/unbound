/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/loadout_panel_model.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/weapon_ttk.hpp"

namespace unbound::app {

namespace {

/// \brief `value` rounded to the nearest integer and printed.
std::string formatInt(double value) {
    return std::to_string(static_cast<long long>(std::llround(value)));
}

/// \brief `value` printed with `decimals` decimal places, as `snprintf` "%.Nf" prints it.
std::string formatFixed(double value, int decimals) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, value);
    return std::string(buf);
}

/// \brief `number` (a "%.Nf" print) without the trailing zeros of its fraction, and without the
///   point when no fraction digit is left: "1.80" -> "1.8", "1.00" -> "1", "0.07" -> "0.07".
std::string withoutTrailingZeros(std::string number) {
    if (number.find('.') == std::string::npos) return number;
    while (number.back() == '0') number.pop_back();
    if (number.back() == '.') number.pop_back();
    return number;
}

std::string_view categoryLabel(weapon::WeaponCategoryType category) {
    return weapon::name(category);
}

/// \brief Which stat a card line shows, so a preview matches lines by stat, not position.
enum class StatKey : std::uint8_t {
    k_dps,
    k_splash_dps,
    k_hits,
    k_refill,
    k_per_hit,
    k_knockback,
    k_rate,
    k_cooldown,
    k_speed,
    k_splash,
    k_magazine,
    k_reload
};

/// \brief One numeric card line before deltas: its text and its value as displayed.
struct NumericLine {
    StatKey key = StatKey::k_dps;
    std::string text;
    long long scaled = 0;  ///< The displayed value times 10^decimals.
    int decimals = 0;
    bool higher_is_better = true;
};

/// \brief A numeric line for `value` printed at `decimals` between `prefix` and `suffix`.
/// \detail `scaled` is read back from the printed number so a delta always agrees with the text.
NumericLine numericLine(StatKey key, std::string_view prefix, double value, int decimals,
                        std::string_view suffix, bool higher_is_better) {
    std::string const number = formatFixed(value, decimals);
    double const shown = std::strtod(number.c_str(), nullptr);
    return NumericLine{key, std::string(prefix) + number + std::string(suffix),
                       std::llround(shown * std::pow(10.0, decimals)), decimals, higher_is_better};
}

/// \brief The "hits <l>/<m>/<h>" line of `stats`; it never carries a delta.
NumericLine hitsLine(WeaponStats const& stats) {
    std::string text = "hits ";
    for (std::size_t i = 0; i < stats.hits_to_kill.size(); ++i) {
        if (i > 0) text += '/';
        text += std::to_string(stats.hits_to_kill[i]);
    }
    return NumericLine{.key = StatKey::k_hits, .text = std::move(text)};
}

/// \brief The card lines of a non-melee weapon, per `loadoutPanelModel`'s own \detail.
std::vector<NumericLine> weaponLines(WeaponStats const& stats) {
    std::vector<NumericLine> lines;
    if (std::int64_t const dps = shownDps(stats.dps); dps > 0) {
        lines.push_back(numericLine(StatKey::k_dps, "dps ", static_cast<double>(dps), 0, "", true));
    }
    if (std::int64_t const splash_dps = shownDps(stats.splash_dps); splash_dps > 0) {
        lines.push_back(numericLine(StatKey::k_splash_dps, "splash dps ",
                                    static_cast<double>(splash_dps), 0, "", true));
    }
    if (stats.pouch_refill_s > 0.0) {
        lines.push_back(hitsLine(stats));
        lines.push_back(numericLine(StatKey::k_refill, "refill ",
                                    static_cast<double>(std::llround(stats.pouch_refill_s)), 0,
                                    " s", false));
    }
    lines.push_back(numericLine(StatKey::k_per_hit, "per hit ",
                                static_cast<double>(std::llround(stats.shot_damage)), 0, "", true));
    lines.push_back(numericLine(StatKey::k_knockback, "knockback ",
                                static_cast<double>(std::llround(stats.knockback_ns)), 0,
                                " N\xC2\xB7s", true));
    lines.push_back(numericLine(StatKey::k_rate, "rate ", stats.shots_per_second, 2, "/s", true));
    if (stats.cooldown_s > 0.0) {
        NumericLine cooldown =
            numericLine(StatKey::k_cooldown, "cooldown ", stats.cooldown_s, 2, " s", false);
        cooldown.text = "cooldown " + withoutTrailingZeros(formatFixed(stats.cooldown_s, 2)) + " s";
        lines.push_back(std::move(cooldown));
    }
    lines.push_back(numericLine(StatKey::k_speed, "speed ",
                                static_cast<double>(std::llround(stats.muzzle_speed_kph)), 0,
                                " km/h", true));
    if (stats.splash_radius_m > 0.0) {
        lines.push_back(
            numericLine(StatKey::k_splash, "splash ", stats.splash_radius_m, 1, " m", true));
    }
    if (stats.magazine > 0) {
        lines.push_back(numericLine(StatKey::k_magazine, "magazine ",
                                    static_cast<double>(stats.magazine), 0, "", true));
        lines.push_back(
            numericLine(StatKey::k_reload, "reload ", stats.magazine_reload_s, 1, " s", false));
    }
    return lines;
}

/// \brief `diff` (in units of 10^-decimals) printed with an explicit sign at `decimals`.
std::string formatDelta(long long diff, int decimals) {
    double const value = static_cast<double>(diff) / std::pow(10.0, decimals);
    std::string const magnitude = formatFixed(std::fabs(value), decimals);
    return (diff > 0 ? "+" : "-") + magnitude;
}

/// \brief `preview`'s lines, each with a delta against the same stat's line in `current`.
std::vector<StatLineView> diffLines(std::vector<NumericLine> const& preview,
                                    std::vector<NumericLine> const& current) {
    std::vector<StatLineView> out;
    for (NumericLine const& line : preview) {
        StatLineView view{line.text, std::nullopt, DeltaSense::k_neutral};
        for (NumericLine const& old : current) {
            if (old.key != line.key) continue;
            long long const diff = line.scaled - old.scaled;
            if (diff != 0) {
                view.delta = formatDelta(diff, line.decimals);
                view.sense = (diff > 0) == line.higher_is_better ? DeltaSense::k_better
                                                                 : DeltaSense::k_worse;
            }
        }
        out.push_back(std::move(view));
    }
    return out;
}

/// \brief `lines` as card lines without deltas (`k_neutral` sense).
std::vector<StatLineView> plainLines(std::vector<NumericLine> const& lines) {
    std::vector<StatLineView> out;
    for (NumericLine const& line : lines) out.push_back(StatLineView{line.text});
    return out;
}

/// \brief The melee card lines of `w`: `meleeStatLines(w)` without its first (name) line.
std::vector<StatLineView> meleeLines(weapon::WeaponType w) {
    std::vector<std::string> const text = meleeStatLines(w);
    std::vector<StatLineView> out;
    for (std::size_t i = 1; i < text.size(); ++i) out.push_back(StatLineView{text[i]});
    return out;
}

/// \brief A card title, "<label>: <display name of w>".
std::string title(std::string const& label, weapon::WeaponType w) {
    return label + ": " + std::string(weapon::describe(w).display_name);
}

/// \brief Each slot's card label ("Melee", "1".."4" over the positions the suit has, "Arm").
std::array<std::string, k_inventory_slot_count> slotLabels(suit::SuitType suit) {
    std::array<std::string, k_inventory_slot_count> labels;
    labels[static_cast<std::size_t>(InventorySlot::k_melee)] = "Melee";
    labels[static_cast<std::size_t>(InventorySlot::k_arm)] = "Arm";
    int number = 0;
    for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                     InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (suitHasSlot(suit, slot))
            labels[static_cast<std::size_t>(slot)] = std::to_string(++number);
    }
    return labels;
}

/// \brief The cards of `row` in slot order, per `loadoutPanelModel`'s own \detail.
std::vector<WeaponCardView> weaponCards(LoadoutScreenRow const& row, LoadoutStats const& stats,
                                        std::optional<InventorySlot> focused_slot,
                                        std::optional<SlotPreview> preview) {
    std::array<std::string, k_inventory_slot_count> const labels = slotLabels(row.loadout.suit);
    std::vector<WeaponCardView> cards;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        bool const melee = slot == InventorySlot::k_melee;
        weapon::WeaponType const occupant = row.loadout.weapons[i];
        std::optional<WeaponStats> const& current = stats.weapons[i];
        bool const has_card = melee || current.has_value();
        bool const previewed = preview.has_value() && preview->slot == slot;

        WeaponCardView card;
        card.slot = slot;
        card.focused = focused_slot == slot;
        if (previewed) {
            if (!melee && preview->weapon == weapon::WeaponType::k_none) continue;
            card.preview = true;
            card.title = title(labels[i], preview->weapon) + " (preview)";
            if (melee) {
                card.lines = meleeLines(preview->weapon);
            } else {
                std::vector<NumericLine> const lines = weaponLines(weaponStats(preview->weapon));
                if (current.has_value()) {
                    std::vector<NumericLine> const old = weaponLines(*current);
                    card.lines = diffLines(lines, old);
                } else {
                    card.lines = plainLines(lines);
                }
            }
        } else if (has_card) {
            card.title = title(labels[i], occupant);
            card.lines = melee ? meleeLines(occupant) : plainLines(weaponLines(*current));
        } else {
            continue;
        }
        cards.push_back(std::move(card));
    }
    return cards;
}

}  // namespace

LoadoutPanelModel loadoutPanelModel(LoadoutScreenRow const& row,
                                    std::optional<InventorySlot> focused_slot,
                                    std::optional<SlotPreview> preview) {
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel model;

    model.suit_lines = {
        std::string(stats.suit_name),
        "Hitpoints " + std::to_string(stats.armor_max),
        "Shield " + std::to_string(stats.shield_max),
        "Energy " + std::to_string(stats.energy_max) + " (+" +
            std::to_string(stats.energy_regen_per_s) + "/s)",
        "Mass " + formatInt(stats.mass_kg) + " kg",
        "Thrusters " + std::to_string(stats.thruster_count),
        "Weapon slots " + std::to_string(stats.weapon_slot_count),
    };

    for (CapacityPipRow const& cap_row : stats.capacity_rows) {
        std::string const number =
            cap_row.position.has_value()
                ? std::to_string(static_cast<int>(*cap_row.position) -
                                 static_cast<int>(InventorySlot::k_weapon_1) + 1)
                : std::string("-");
        model.capacity_rows.push_back(
            CapacityRowView{number + " " + std::string(categoryLabel(cap_row.category)),
                            cap_row.pips, cap_row.filled});
    }

    model.weapon_cards = weaponCards(row, stats, focused_slot, preview);

    model.arm_lines = {stats.arm_line};
    if (armItem(row.loadout) == ArmItem::k_grenade) {
        weapon::WeaponType const throwable = armWeapon(row.loadout);
        model.grenade_lines = {
            grenadeChassisDescription(weapon::behavior(throwable)),
            grenadePayloadDescription(weapon::payload(throwable)),
            grenadeBlastLine(weapon::behavior(throwable), weapon::payload(throwable))};
    }
    if (!stats.arm_can_handle_flag) model.warning = std::string(k_arm_flag_warning);

    return model;
}

}  // namespace unbound::app
