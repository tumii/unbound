/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/window_mode.hpp"
#include "unbound/common/gender.hpp"

// The first-start setup wizard's model: whether a config dir still needs a player, the player-set
// creation and selection the panel's nameplate and wizard drive, and the pure display/key presets
// the wizard's steps apply. No sockets; the only side effects are the documented file writes in
// the config dir.
namespace unbound {

/// \brief The detail level of the setup wizard's display step.
enum class DetailLevel : std::uint8_t { k_low, k_medium, k_high };

/// \brief The key scheme of the setup wizard's key step.
enum class KeyScheme : std::uint8_t { k_simplified, k_advanced };

/// \brief One known player of a config dir.
struct PlayerEntry {
    std::string config_name;          ///< the set's slug (`<config_name>.player.cfg`)
    std::string player_name;          ///< that file's player_name
    std::array<int, 3> suit_rgb{};    ///< player_color channels 0..255
    std::array<int, 3> effect_rgb{};  ///< effect_color channels 0..255
};

/// \brief The smallest and largest window size the display step accepts (the UI reference size,
///   render/ui_scale.hpp, to 8K).
inline constexpr int k_setup_min_width = 1280;  ///< = k_ui_reference_width
inline constexpr int k_setup_max_width = 7680;
inline constexpr int k_setup_min_height = 720;  ///< = k_ui_reference_height
inline constexpr int k_setup_max_height = 4320;

/// \brief The body of POST /setup/display's 400 reply for a size outside the accepted range.
inline constexpr char const* k_setup_display_range_text =
    "the display must be between 1280x720 and 7680x4320\n";

/// \brief Whether `dir` has no player selection yet: true exactly when `dir`/active.cfg does not
///   exist (a missing dir counts as missing). An existing active.cfg, even one naming "default"
///   or empty, is false.
[[nodiscard]] bool firstStartNeeded(std::string const& dir);

/// \brief Creates a fresh player set and makes it active for all nine domains.
/// \detail Starts from freshPlayerConfig(dir) (default's domains, the tutorial loadouts), sets
///   player_name = `name` with surrounding whitespace (space, tab, CR, LF, VT, FF) trimmed,
///   player_color/effect_color from the channels, player_gender = genderName(`gender`) (a call
///   without `gender` writes "male"), and player_uid = generatePlayerUid(). The slug is
///   uniqueConfigName(dir, configNameFromPlayerName(trimmed name)); an existing set is never
///   overwritten: when any domain file of that slug (`<slug>.<domain>.cfg` for any
///   allConfigSections() domain) already exists, which happens when the base and all of
///   `<base>-2`..`<base>-99` are taken, it returns nullopt and writes nothing. installPlayerConfig
///   then writes the set. Returns the slug, or nullopt when the trimmed name is empty, a channel is
///   outside 0..255, every candidate slug is taken, or installPlayerConfig fails (active.cfg is
///   then left as it was; domain files written before the failure stay). Nothing is written on a
///   nullopt from an empty name, a bad channel or a taken slug.
/// \pre `gender` is a declared enumerator.
/// \post On success: readActiveSelection(dir) maps every domain to the slug, firstStartNeeded
///   is false, and the slug is a listPlayers entry.
[[nodiscard]] std::optional<std::string> createPlayerSet(std::string const& dir,
                                                         std::string const& name,
                                                         std::array<int, 3> suit_rgb,
                                                         std::array<int, 3> effect_rgb,
                                                         Gender gender = Gender::k_male);

/// \brief `config` with the display step's answers applied (graphics and hud domains only).
/// \detail Sets window_width = `width`, window_height = `height`, window_mode =
///   windowModeToken(`mode`) and ui_scale_percent = `ui_scale_percent`; for every level render_mode
///   = "3d"; view_mode is left as it was. Per level:
///   - k_low: glow_percent 0, local_lights 0, suit_model "capsule", death_debris false;
///   - k_medium: glow_percent = GameConfig{}.glow_percent, local_lights =
///     GameConfig{}.local_lights, suit_model "body", death_debris true;
///   - k_high: glow_percent = GameConfig{}.glow_percent, local_lights =
///     GameConfig{}.local_lights, suit_model "mesh", death_debris true.
///   The hud_element_1..64 fields are replaced by fitHudLines(their current values,
///   uiViewport(width, height, ui_scale_percent).width, uiViewport(width, height,
///   ui_scale_percent).height).lines (the logical viewport, render/ui_scale.hpp). Every other field
///   (spectator_element_* included) is returned unchanged. Pure.
/// \pre k_setup_min_width <= width <= k_setup_max_width && k_setup_min_height <= height <=
///   k_setup_max_height && k_min_ui_scale_percent <= ui_scale_percent <= k_max_ui_scale_percent.
[[nodiscard]] GameConfig applyDisplaySetup(GameConfig config, int width, int height,
                                           WindowMode mode, DetailLevel detail,
                                           int ui_scale_percent);

/// \brief `config` with its input domain replaced by a key scheme built on `defaults`.
/// \detail k_advanced: every input-domain field takes `defaults`' value. k_simplified: the same
///   as k_advanced, then bind_up_jump_jet = {"Mouse Right", ""}, bind_ski = {"Space", ""},
///   bind_jet, bind_up_jump, bind_ski_down, bind_up and bind_down = {"", ""} (both slots
///   unbound), jet_down_enabled = false, attach_mode = "hold", attach_with_ski = true. Fields of
///   the other five domains are returned unchanged. Pure.
[[nodiscard]] GameConfig applyKeyScheme(GameConfig config, GameConfig const& defaults,
                                        KeyScheme scheme);

/// \brief The answers of the setup wizard's key step. The member defaults are the step's
///   preselection, which yields the shipped default layout.
struct KeyWizardAnswers {
    bool jet_up = false;    ///< the jet key always thrusts up
    bool jet_jump = false;  ///< with jet_up: the jet key also jumps (read only when jet_up)
    bool down_jet = true;   ///< a down-jet is enabled
    bool ski_down = false;  ///< with down_jet: the down-jet rides on the ski key (read only when
                            ///< down_jet)
};

/// \brief `config` with its input domain replaced by the layout the key answers describe, built
///   on `defaults`.
/// \detail Every input-domain field first takes `defaults`' value. Then:
///   - `jet_up && jet_jump`: bind_up_jump_jet = defaults.bind_jet, bind_jet = {"", ""};
///   - `jet_up && !jet_jump`: bind_up_jet = defaults.bind_jet, bind_jet = {"", ""};
///   - `!jet_up`: no jet change (`jet_jump` is ignored);
///   - `!down_jet`: jet_down_enabled = false, bind_down = {"", ""}, bind_ski_down = {"", ""}
///     (`ski_down` is ignored);
///   - `down_jet && ski_down`: jet_down_enabled = true, bind_ski_down = defaults.bind_ski,
///     bind_ski = {"", ""}, bind_down = {"", ""};
///   - `down_jet && !ski_down`: jet_down_enabled = true.
///   Every other input field keeps `defaults`' value; fields of the other domains are returned
///   unchanged. With `KeyWizardAnswers{}` and a `defaults` whose jet_down_enabled is true, the
///   input domain equals `defaults`'. Pure.
[[nodiscard]] GameConfig applyKeyWizard(GameConfig config, GameConfig const& defaults,
                                        KeyWizardAnswers answers);

/// \brief `config` after the setup wizard's veteran choice ("I am a veteran, give me the gist").
/// \detail tutorial_completed = true. When `config`'s loadouts domain equals `tutorial`'s
///   (!domainDiffers(k_loadouts, config, tutorial)) -- the set still holds the newcomer
///   loadouts it was created with -- every loadouts field takes `defaults`' value; otherwise the
///   loadouts are kept. Every field outside tutorial_completed and the loadouts domain is
///   returned unchanged. Pure.
[[nodiscard]] GameConfig applyVeteranSetup(GameConfig config, GameConfig const& tutorial,
                                           GameConfig const& defaults);

/// \brief Every player set in `dir`: each name of discoverConfigNames(dir, k_player) except the
///   protected "default" whose `<name>.player.cfg` exists, read with parseGameConfigDomain (onto
///   the schema defaults; a field the file lacks or carries malformed reads as its schema value).
///   Sorted by config_name. A missing dir yields an empty list.
[[nodiscard]] std::vector<PlayerEntry> listPlayers(std::string const& dir);

/// \brief Whether `config_name` names a selectable player set in `dir`: it passes
///   isValidConfigName, is not protected, and `dir`/`<config_name>.player.cfg` is a regular file.
[[nodiscard]] bool isKnownPlayer(std::string const& dir, std::string const& config_name);

/// \brief Makes `config_name` the active set for all nine domains.
/// \detail Returns false, writing nothing, when !isKnownPlayer(dir, config_name). Otherwise
///   fills in missing domain files (ensureNamedConfigFiles), then writes active.cfg
///   (writeActiveSelectionForName), and returns true exactly when afterwards all nine
///   `<config_name>.<domain>.cfg` exist and readActiveSelection(dir) maps every domain to
///   `config_name`. A false from a failed write may leave domain files or a partial active.cfg
///   behind.
[[nodiscard]] bool selectPlayer(std::string const& dir, std::string const& config_name);

}  // namespace unbound
