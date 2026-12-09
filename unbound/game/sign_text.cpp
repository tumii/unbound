/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/sign_text.hpp"

#include <cmath>
#include <cstdio>
#include <string_view>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/weapon_ttk.hpp"

namespace unbound {
inline namespace game {
namespace {

/// \brief `s` with every non-ASCII UTF-8 sequence and every other byte outside 0x20..0x7E
///   replaced by one space.
std::string printableAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    bool in_sequence = false;
    for (char const ch : s) {
        auto const byte = static_cast<unsigned char>(ch);
        if (byte >= 0x80U) {
            bool const continuation = (byte & 0xC0U) == 0x80U;
            if (!continuation || !in_sequence) out.push_back(' ');
            in_sequence = true;
            continue;
        }
        in_sequence = false;
        out.push_back(byte >= 0x20U && byte <= 0x7EU ? ch : ' ');
    }
    return out;
}

/// \brief `s` split at `sep`, every piece kept (empty ones included).
std::vector<std::string> splitAt(std::string_view s, char sep) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (true) {
        std::size_t const at = s.find(sep, start);
        if (at == std::string_view::npos) {
            out.emplace_back(s.substr(start));
            return out;
        }
        out.emplace_back(s.substr(start, at - start));
        start = at + 1;
    }
}

/// \brief `name` wrapped greedily at spaces to at most k_sign_wrap_columns characters per line; a
///   one-character word is bound to the word before it; a longer word or pair stands alone on its
///   line.
std::vector<std::string> wrapName(std::string_view name) {
    std::vector<std::string> words;
    for (std::string const& word : splitAt(printableAscii(name), ' ')) {
        if (word.empty()) continue;
        if (word.size() == 1 && !words.empty()) {
            words.back() += ' ';
            words.back() += word;
        } else {
            words.push_back(word);
        }
    }
    std::vector<std::string> lines;
    std::string line;
    for (std::string const& word : words) {
        if (line.empty()) {
            line = word;
        } else if (line.size() + 1 + word.size() <= k_sign_wrap_columns) {
            line += ' ';
            line += word;
        } else {
            lines.push_back(line);
            line = word;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

/// \brief `v` printed with one decimal.
std::string oneDecimal(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

/// \brief `v` rounded to the nearest integer, printed.
std::string rounded(double v) { return std::to_string(std::llround(v)); }

/// \brief The stat lines of a weapon (see signLines).
std::vector<std::string> weaponStatLines(weapon::WeaponType w) {
    std::vector<std::string> lines;
    if (weapon::category(w) == weapon::WeaponCategoryType::k_melee) {
        for (std::string const& l : meleeStatLines(w)) lines.push_back(printableAscii(l));
        return lines;
    }
    if (weapon::describe(w).firing.pellets == 0) return lines;
    WeaponStats const s = weaponStats(w);
    if (shownDps(s.dps) > 0) lines.push_back("DPS " + std::to_string(shownDps(s.dps)));
    if (shownDps(s.splash_dps) > 0)
        lines.push_back("SPLASH DPS " + std::to_string(shownDps(s.splash_dps)));
    if (s.pouch_refill_s > 0.0) {
        std::string hits = "HITS ";
        for (std::size_t i = 0; i < s.hits_to_kill.size(); ++i) {
            if (i > 0) hits += '/';
            hits += std::to_string(s.hits_to_kill[i]);
        }
        lines.push_back(hits);
        lines.push_back("REFILL " + rounded(s.pouch_refill_s) + " S");
    }
    if (s.shot_damage > 0.0) lines.push_back("PER HIT " + rounded(s.shot_damage));
    if (s.shots_per_second > 0.0) lines.push_back("SHOTS/S " + oneDecimal(s.shots_per_second));
    if (s.muzzle_speed_kph > 0.0) lines.push_back("SPEED " + rounded(s.muzzle_speed_kph) + " KM/H");
    if (s.splash_radius_m > 0.0) lines.push_back("SPLASH " + oneDecimal(s.splash_radius_m) + " M");
    if (s.magazine > 0) {
        lines.push_back("MAGAZINE " + std::to_string(s.magazine) + ", RELOAD " +
                        oneDecimal(s.magazine_reload_s) + " S");
    }
    return lines;
}

/// \brief The six stat lines of a suit (see signLines).
std::vector<std::string> suitStatLines(suit::SuitType t) {
    LoadoutStats const s = loadoutStats(defaultLoadout(t));
    return {
        "ARMOR " + std::to_string(s.armor_max),
        "SHIELD " + std::to_string(s.shield_max),
        "ENERGY " + std::to_string(s.energy_max),
        "REGEN " + std::to_string(s.energy_regen_per_s) + "/S",
        "MASS " + rounded(s.mass_kg) + " KG",
        "WEAPONS " + std::to_string(s.weapon_slot_count),
    };
}

/// \brief `lines` with `prefix` inserted as the first line when it is non-empty.
std::vector<std::string> withPrefix(std::string const& prefix, std::vector<std::string> lines) {
    if (!prefix.empty()) lines.insert(lines.begin(), prefix);
    return lines;
}

}  // namespace

std::vector<std::string> signLines(SignContent const& content) {
    switch (content.source) {
        case SignSource::k_text: {
            std::vector<std::string> lines = splitAt(content.text, '\n');
            for (std::string& l : lines) l = printableAscii(l);
            return lines;
        }
        case SignSource::k_weapon_name:
            return withPrefix(content.text, wrapName(weapon::displayName(content.weapon)));
        case SignSource::k_weapon_stats:
            return weaponStatLines(content.weapon);
        case SignSource::k_suit_name:
            return withPrefix(content.text, wrapName(suit::displayName(content.suit)));
        case SignSource::k_suit_stats:
            return suitStatLines(content.suit);
    }
    return {};
}

}  // namespace game
}  // namespace unbound
