/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/hud_layout.hpp"

namespace unbound::shell {

/// \brief The minimum time between two polls of the hud and crosshair files on disk.
inline constexpr std::int64_t k_hud_poll_interval_ns = 1'000'000'000;

/// \brief The live HUD layouts and crosshair set, and the file watches that keep them current.
struct HotReloadState {
    /// The player layout's 64 config lines `hud_layout` was last parsed from.
    std::array<std::string, 64> last_hud_lines{};
    /// The player HUD layout; a broken line stays reported in its `errors`.
    render::HudLayout hud_layout;
    /// The spectator layout's 64 config lines `spectator_hud_layout` was last parsed from.
    std::array<std::string, 64> last_spectator_hud_lines{};
    /// The spectator HUD layout, drawn while watching or in a replay.
    render::HudLayout spectator_hud_layout;
    /// `render::teamlessSpectatorLayout(spectator_hud_layout)`, kept in step with it: set by
    /// `makeHotReloadState` and every re-parse of `spectator_hud_layout` in `updateHotReload`.
    render::HudLayout teamless_spectator_hud_layout;
    /// Goes up by one each time `makeHotReloadState` or `updateHotReload` parses a layout (the
    /// player, the spectator or both); a reader caching something built from the layouts
    /// compares it.
    std::uint64_t layouts_generation = 0;
    /// The crosshair file name the player layout's first enabled crosshair element names.
    std::string crosshair_name;
    /// `<config_dir>/<crosshairFileName(crosshair_name)>`.
    std::string crosshair_path;
    /// The parsed crosshair file; empty when it could be stat'ed but not read.
    render::CrosshairSet crosshair_set;
    /// The crosshair file's modification stamp at its last load (default when unreadable).
    std::filesystem::file_time_type crosshair_file_last_write{};
    /// The active hud domain file the poll watches.
    std::string hud_file_path;
    /// That file's modification stamp at its last read (default when unreadable or re-targeted).
    std::filesystem::file_time_type hud_file_last_write{};
    /// The clock value of the last poll.
    std::int64_t last_hud_poll_ns = 0;
};

/// \brief What the app applies after `updateHotReload`.
struct HotReloadOutput {
    /// The hud domain re-read from disk on a changed stamp; the app copies its hud fields into
    /// its config with `copyHudDomainFields`. Unset when nothing was re-read.
    std::optional<GameConfig> hud_domain;
    /// Whether the spectator layout was re-parsed this call (the HUD scrub drags then reset).
    bool spectator_layout_changed = false;
};

/// \brief The path of the hud domain's active file: `<config_dir>/` plus the hud domain file name
///   of the hud entry of `config_dir`'s active selection, or of `default` when it has none.
[[nodiscard]] std::string activeHudFilePath(std::string const& config_dir);

/// \brief Copies the hud domain's fields (every `ConfigSection::k_hud` string field) from `src`
///   onto `*dst`, leaving every other field of `*dst` unchanged.
/// \pre `dst` is non-null.
void copyHudDomainFields(GameConfig const& src, GameConfig* dst);

/// \brief The initial state: both layouts parsed from `config` (errors logged) and
///   `teamless_spectator_hud_layout` derived from the spectator layout, the crosshair set
///   the player layout names loaded from `config_dir` with its stamp, the active hud file
///   resolved with its stamp, `last_hud_poll_ns = now_ns`, and `layouts_generation = 1`.
/// \detail A file that cannot be stat'ed keeps a default stamp; an unreadable crosshair file
///   logs once and leaves the set empty.
[[nodiscard]] HotReloadState makeHotReloadState(GameConfig const& config,
                                                std::string const& config_dir, std::int64_t now_ns);

/// \brief One frame of hot reload: polls the hud and crosshair files and re-parses changed
///   layouts.
/// \detail Poll, only when `now_ns - last_hud_poll_ns >= k_hud_poll_interval_ns` (which then sets
///   `last_hud_poll_ns = now_ns`):
///   - the active hud file is re-resolved (`activeHudFilePath`); a changed path is watched from a
///     reset stamp, so it is re-read on this poll whenever it exists;
///   - a hud file whose stamp differs from the recorded one is read and parsed as the hud domain
///     (over a default config) into `hud_domain`, and the stamp recorded; a file that cannot be
///     stat'ed gives no `hud_domain`; one that can be stat'ed but not opened, or is empty, parses
///     as `GameConfig{}`, so `hud_domain` carries the default hud lines;
///   - a crosshair file whose stamp differs reloads `crosshair_set` and records the stamp; one
///     that cannot be stat'ed (deleted since the last poll) keeps the old set; one that can be
///     stat'ed but not read logs "cannot read" and empties the set.
///   Every call, from `config` with `hud_domain`'s hud fields copied over it when one was read
///   this call (so a disk edit shows in the same frame):
///   - changed spectator lines re-parse `spectator_hud_layout` (errors logged and kept in its
///     `errors`), re-derive `teamless_spectator_hud_layout` from it and set
///     `spectator_layout_changed`;
///   - changed player lines re-parse `hud_layout` (errors logged and kept); when the crosshair
///     name it gives changed, `crosshair_path` is re-targeted, the set reloaded and its stamp
///     recorded. A layout with no enabled crosshair element gives the name "", so the watch
///     re-targets to `<config_dir>/.crosshair.cfg`; with no such file that logs "cannot read" and
///     empties the set.
///   A call that re-parses either layout or both raises `layouts_generation` by one. Unchanged
///   lines leave the layouts and `layouts_generation` untouched. Reads the filesystem and writes
///   the log; otherwise a function of its arguments.
[[nodiscard]] HotReloadOutput updateHotReload(HotReloadState& state, std::int64_t now_ns,
                                              GameConfig const& config,
                                              std::string const& config_dir);

}  // namespace unbound::shell
