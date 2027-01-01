/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

// The game's release names and the kernel each one shipped. A name is `YYCWA`; the table
// `k_game_versions` maps every released name to the kernel identity hashes and the snapshot
// format version of its commit.
namespace unbound {

/// \brief A release name `YYCWA`: the ISO 8601 week-numbering year's last two digits, the ISO
///   week and a letter counting the week's releases from 'A'.
/// \detail Ordering is lexicographic over (year, week, letter), which is release order within a
///   century.
struct GameVersion {
    std::uint8_t year = 0;  ///< 0..99
    std::uint8_t week = 1;  ///< 1..53
    char letter = 'A';      ///< 'A'..'Z'
    friend constexpr auto operator<=>(GameVersion const&, GameVersion const&) = default;
};

/// \brief Whether `v` names a release: `year <= 99`, `1 <= week <= 53`, `'A' <= letter <= 'Z'`.
/// \detail No calendar check: week 53 is valid for every year. Lowercase letters are invalid. Pure.
[[nodiscard]] constexpr bool isValidGameVersion(GameVersion v) {
    return v.year <= 99 && v.week >= 1 && v.week <= 53 && v.letter >= 'A' && v.letter <= 'Z';
}

/// \brief The five-character text form: year and week as two zero-padded decimal digits each,
///   then the letter. Examples: {26, 50, 'A'} -> "2650A"; {27, 1, 'C'} -> "2701C";
///   {0, 53, 'Z'} -> "0053Z".
/// \pre `isValidGameVersion(v)`; otherwise undefined.
[[nodiscard]] inline std::string formatGameVersion(GameVersion v) {
    std::string text;
    text.push_back(static_cast<char>('0' + v.year / 10));
    text.push_back(static_cast<char>('0' + v.year % 10));
    text.push_back(static_cast<char>('0' + v.week / 10));
    text.push_back(static_cast<char>('0' + v.week % 10));
    text.push_back(v.letter);
    return text;
}

/// \brief One released version and the kernel it shipped: kernel_identity_test's two hashes and
///   the snapshot format version at the commit that cut it.
struct GameVersionRecord {
    GameVersion version;
    std::uint64_t kernel_identity_hash = 0;
    std::uint64_t ski_lock_identity_hash = 0;
    std::uint8_t snapshot_format_version = 0;
};

/// \brief Whether `table` is a well-formed release history.
/// \detail True when `table` is non-empty and, for every row i:
///   - `isValidGameVersion(table[i].version)`;
///   - for i > 0, `table[i-1].version < table[i].version`;
///   - `table[i].version.letter == 'A'` when i == 0 or row i-1 has another (year, week), and
///     otherwise row i-1's letter + 1.
///   The hashes and snapshot versions are not checked. Pure.
[[nodiscard]] constexpr bool isGameVersionTableValid(std::span<GameVersionRecord const> table) {
    if (table.empty()) return false;
    for (std::size_t i = 0; i < table.size(); ++i) {
        GameVersion const v = table[i].version;
        if (!isValidGameVersion(v)) return false;
        if (i == 0) {
            if (v.letter != 'A') return false;
            continue;
        }
        GameVersion const previous = table[i - 1].version;
        if (!(previous < v)) return false;
        bool const same_week = previous.year == v.year && previous.week == v.week;
        char const expected = same_week ? static_cast<char>(previous.letter + 1) : 'A';
        if (v.letter != expected) return false;
    }
    return true;
}

/// \brief Every released version, oldest first. A row is appended only at the end of a plan
///   series whose kernel hashes, snapshot version, replay layout or net message layout differ
///   from the last row.
///   Rows are never edited or removed.
inline constexpr std::array k_game_versions = {
    GameVersionRecord{{26, 49, 'A'}, 0xee984015f120775cULL, 0xeab0b9a4ca1916aaULL, 84},
    GameVersionRecord{{26, 50, 'A'}, 0xe873cc075fe586f1ULL, 0xfb37eaff72c91d7aULL, 85},
    GameVersionRecord{{26, 50, 'B'}, 0xe873cc075fe586f1ULL, 0xfb37eaff72c91d7aULL, 85},
    GameVersionRecord{{26, 50, 'C'}, 0x8c43565b2cb25b1fULL, 0xee43f59fd28bb8c6ULL, 86},
    GameVersionRecord{{26, 51, 'A'}, 0x198460c6c9e081e4ULL, 0xe5632ae905aadc86ULL, 87},
    GameVersionRecord{{26, 52, 'A'}, 0x7cd39865533e2d6bULL, 0xe5632ae905aadc86ULL, 87},
    GameVersionRecord{{26, 52, 'B'}, 0xac05d477419d1032ULL, 0xaf485e939a4df20aULL, 88},
    GameVersionRecord{{26, 52, 'C'}, 0xb0b95827e35d456cULL, 0x73a55248cd1ff7d8ULL, 89},
    GameVersionRecord{{26, 53, 'A'}, 0xa27bce140504434cULL, 0xf4e7191e57183c9cULL, 90},
    GameVersionRecord{{26, 53, 'B'}, 0xa27bce140504434cULL, 0xf4e7191e57183c9cULL, 90},
    GameVersionRecord{{26, 53, 'C'}, 0xa27bce140504434cULL, 0xf4e7191e57183c9cULL, 90},
    GameVersionRecord{{26, 53, 'D'}, 0x1b63e9ec9d7c7dc4ULL, 0x58afb3f98402b134ULL, 91},
};
static_assert(isGameVersionTableValid(k_game_versions));

/// \brief This build's version: the newest row of `k_game_versions`.
inline constexpr GameVersion k_game_version = k_game_versions.back().version;

}  // namespace unbound
