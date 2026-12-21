/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/shell/time_scale.hpp"

// The in-game settings menu: a modal ImGui overlay that walks the same
// descriptor table (game_config_fields.hpp) the browser config UI's /schema
// consumes, rendering one widget per field kind directly in-process -- no
// localhost round-trip. The fields fieldAppliesLive names apply live; every
// other field takes effect on the next start.
namespace unbound::app {

/// \brief The ImGui widget a FieldSpec alternative renders as.
enum class ConfigWidgetKind {
    k_slider_int,
    k_checkbox,
    k_slider_float,
    k_input_text,
    k_combo,
    k_color_edit,
    k_keybind_capture,
};

/// \brief Maps a FieldSpec alternative to the widget it renders as.
/// \detail Pure, unit-testable without ImGui.
[[nodiscard]] ConfigWidgetKind widgetKindForField(FieldSpec const& spec);

/// \brief Whether an edit to this field takes effect in the running game with no restart.
/// \detail True for every field of the input, player, hud, recording and loadouts domains; in
///   sound for every field except the six voice pack keys voice_pack_deep, voice_pack_core,
///   voice_pack_merc, voice_pack_deep_female, voice_pack_core_female and voice_pack_merc_female
///   (the voice banks are loaded once at start); in game for
///   every field except view_mode (the view the game starts in) and simulated_ping_ms (read at
///   session start); in graphics for window_mode, suit_model, body_motion, death_debris,
///   glow_percent, local_lights, bounds_grid_distance_m, self_view, vsync, max_render_fps and
///   screenshot_dir; in server for spawn_reservation_distance_m only (local play and hosting; a
///   joined client uses the host's value). False for every other field: the six voice pack
///   keys, view_mode, simulated_ping_ms, window_width, window_height,
///   ui_scale_percent, render_mode, mesh_quality and the rest of server (respawn_delay_s included:
///   the host announces it to joiners once at start). main.cpp republishes the volumes to the sound
///   thread on change; window_mode is re-applied to the live SDL_Window* and written back to the
///   active graphics config the moment it changes (app/window_mode_apply.hpp); the other live keys
///   are read off `config` where they are used. Pure; drawConfigMenu tags exactly the false ones
///   "(restart)".
[[nodiscard]] bool fieldAppliesLive(FieldDescriptor const& field);

/// \brief Whether drawConfigMenu draws `field`'s row: false for a hidden field; otherwise true
///   when `show_advanced`; otherwise true iff `!field.advanced` and `field.section` is neither
///   `k_hud` nor `k_loadouts` (the raw HUD and loadout lines have their own editors).
/// \detail Pure. Only the row is gated: the hud and loadouts sections' domain bar, status lines
///   and buttons are drawn regardless.
[[nodiscard]] bool fieldShownInMenu(FieldDescriptor const& field, bool show_advanced);

/// \brief Whether `field` has any effect under `config`'s other values: false for mesh_quality
///   while suit_model is not "mesh" (only mesh suits are built at a mesh quality), true for every
///   other field. drawConfigMenu draws no row for a field this is false for; its value stays.
///   Pure.
[[nodiscard]] bool fieldMattersFor(FieldDescriptor const& field, GameConfig const& config);

/// \brief Writes `config`'s fields for `domain` to `config_dir`'s `<name>.<domain>.cfg` file,
///   overwriting it (creating `config_dir` if needed).
/// \detail Domain-scoped: only that one domain's fields are serialized (game_config.hpp's
///   `serializeGameConfigDomain`), so it never disturbs another domain's saved file with the
///   same `name`. The in-game menu's "save" and the tutorial's completion write
///   (main.cpp) both go through this.
/// \detail A read-only file (`isReadOnlyConfigFile(name, domain)`: any domain of "default", the
///   loadouts of "tutorial") writes nothing and gives no signal (void): callers gate on
///   `isReadOnlyConfigFile` first; main.cpp's tutorial saves only run with a non-protected
///   player set (`tutorial_config_name` is set only for one). The shipped files are read-only
///   input.
void saveConfigDomain(std::string const& config_dir, ConfigSection domain, std::string const& name,
                      GameConfig const& config);

/// \brief What name a domain's "save" click actually saves under: the typed name-field
///   text verbatim, or -- when it's empty -- the domain's currently active/selected config
///   name, so re-saving over the loaded config needs no retyping.
/// \detail Pure; drawDomainBar uses this for the real widget.
[[nodiscard]] std::string resolveSaveAsName(std::string_view save_as_text,
                                            std::string_view active_name);

/// \brief The domains, in allConfigSections() order, whose fields differ between `config` and
///   `saved` (domainDiffers). Pure.
[[nodiscard]] std::vector<ConfigSection> unsavedDomains(GameConfig const& config,
                                                        GameConfig const& saved);

/// \brief What a domain bar's "save" click does.
enum class DomainSaveAction : std::uint8_t {
    k_ignore,  ///< nothing is written and no prompt opens
    k_prompt,  ///< the "Save as new config" prompt opens for the domain
    k_write,   ///< the domain is written under the resolved name
};

/// \brief The action of a "save" click on `domain`'s bar that resolved to `resolved_name`
///   (resolveSaveAsName) while `active_name` is the domain's active config.
/// \detail In this order: k_ignore when `resolved_name == active_name` and `!domain_unsaved` (an
///   unchanged domain saved over its own file: nothing to save, so a read-only active file asks
///   for no new name); k_prompt when isReadOnlyConfigFile(resolved_name, domain); k_write when
///   isValidConfigName(resolved_name); k_ignore otherwise. Pure.
[[nodiscard]] DomainSaveAction domainSaveAction(std::string_view resolved_name,
                                                std::string_view active_name, ConfigSection domain,
                                                bool domain_unsaved);

/// \brief The settings menu's tab label for `section`: configSectionName, except "gfx" for
///   graphics and "rec" for recording, so every tab of the bar is readable at the default width.
///   Pure.
[[nodiscard]] std::string_view configTabLabel(ConfigSection section);

/// \brief The development tab's label and its `ConfigMenuState::select_tab` name.
inline constexpr std::string_view k_development_tab_label = "dev";
inline constexpr std::string_view k_development_tab_name = "development";

/// \brief A window_mode the startup could not show: `requested` is the token the active graphics
///   file holds, `applied` the mode the window shows instead (written into `config`, not saved).
struct WindowModeFallback {
    std::string requested;
    std::string applied;
};

/// \brief The open "save as new config" prompt: which domains it saves, the typed name, and the
///   last rejection message (empty when none).
struct SaveAsPrompt {
    std::vector<ConfigSection> domains;
    std::string name;
    std::string error;
};

// Persistent state for the modal menu across frames: open/closed, each
// domain's active saved-config selection + discovered names (for the
// load and save controls), the per-domain name-field text buffer, and which
// keybind slot (field key + slot 0/1) is currently capturing a key/mouse
// press, if any.
struct ConfigMenuState {
    bool open = false;
    std::string config_dir;
    std::map<ConfigSection, std::string> active_selection;
    std::map<ConfigSection, std::vector<std::string>> discovered_names;
    std::map<ConfigSection, std::string> save_as_name;
    std::optional<std::pair<std::string, int>> capturing;
    bool show_advanced = false;  ///< the "advanced options" tick; kept for the whole run
    std::optional<SaveAsPrompt> save_prompt;  ///< the open "Save as new config" modal, if any
    bool hosting = false;            ///< this process hosts joiners (--host); set once by main.cpp
    bool quit_confirm_open = false;  ///< the "Quit game" confirm is up; openConfigMenu clears it
    /// What the active files hold, per domain: filled by openConfigMenu, updated by every save
    /// and load the menu does. unsavedDomains(config, saved) drives the tab dots and the quit text.
    GameConfig saved;
    /// A tab to select on the next drawConfigMenu frame (a configSectionName or
    /// k_development_tab_name); cleared once applied. The scene viewer's --menu-tab sets it.
    std::optional<std::string> select_tab;
    /// The startup's window-mode fallback, if any (main.cpp sets it once and clears it when a
    /// window-mode change is saved); openConfigMenu reads it.
    std::optional<WindowModeFallback> window_mode_fallback;
};

/// \brief The quit confirm's text: "Quit the game?"; then, when `hosting`, a line "Players
///   connected to you will be dropped."; then, when `unsaved` is non-empty, a line "Unsaved
///   changes in: " + the configSectionName of each, in the given order, joined by ", " + ". Save
///   them in their tabs first." Lines are joined by "\n". Pure.
[[nodiscard]] std::string quitConfirmText(bool hosting, std::span<ConfigSection const> unsaved);

/// \brief Commits `menu->save_prompt`: rejects (sets its `error` non-empty, writes nothing,
///   returns false) a name that fails isValidConfigName or names a read-only file in any prompt
///   domain (isReadOnlyConfigFile; error "<name> is read-only; choose another name"); otherwise
///   writes each prompt domain of `config` to `<name>.<domain>.cfg` under menu->config_dir,
///   makes `name` those domains' active selection, copies those domains of `config` into
///   `menu->saved`, writes active.cfg, refreshes discovered_names, clears save_prompt and returns
///   true. No other domain file is written.
/// \detail The whole active.cfg it writes comes from `menu->active_selection` (the snapshot
///   openConfigMenu took, plus this menu's own loads and saves), never re-read from the file: a
///   change to active.cfg made elsewhere (the browser panel) while the menu is open is
///   overwritten.
/// \pre menu->save_prompt has a value.
bool commitSaveAsPrompt(ConfigMenuState* menu, GameConfig const& config);

/// \brief Opens the menu: seeds active_selection and discovered_names from `config_dir`, and
///   `saved` from each domain's active file (`<name>.<domain>.cfg`; "default" when active.cfg
///   names none, names an invalid name, or names one whose file is missing, as
///   loadGameConfigFromDomains falls back; a missing default file gives that domain's schema
///   defaults).
/// \detail When `window_mode_fallback` is set and the graphics file just read holds its
///   `requested` token, `saved.window_mode` becomes its `applied` token: the window-mode fallback
///   is no unsaved edit. Call once on the toggle-open edge, not every frame. Clears
///   quit_confirm_open; hosting, show_advanced, select_tab and window_mode_fallback are kept.
void openConfigMenu(ConfigMenuState* menu, std::string const& config_dir);

/// \brief Records that `domain`'s active file now holds `on_disk`'s fields of that domain: copies
///   them into `menu->saved`, leaving every other domain of `saved` unchanged.
/// \detail For reads of an active file outside the menu (a HUD hot reload), so the tab's unsaved
///   dot stays true.
void recordDomainSaved(ConfigMenuState* menu, ConfigSection domain, GameConfig const& on_disk);

/// \brief Renders the modal window: every descriptor field in one tab per ConfigSection, each tab
///   with its own load/save bar (game_config.hpp's serializeGameConfigDomain). Edits write
///   straight into `config` via the descriptor member pointers. No-op (returns false) while
///   closed. Returns true when a domain load replaced the input domain's bindings this frame, so
///   the caller re-resolves live bindings (see main.cpp's apply_bindings).
/// \detail Top row: the red "Quit game" button (opens the quit confirm), then on the same line the
///   "advanced options" tick (edits `menu->show_advanced`; UI state only: never written to a
///   config file, never reset by `openConfigMenu`). Below, a tab bar (scroll arrows when the tabs
///   do not fit): one tab per ConfigSection in allConfigSections() order, labelled
///   configTabLabel, marked unsaved (ImGui's unsaved dot) while the domain is in
///   unsavedDomains(*config, menu->saved), then the development tab, labelled
///   k_development_tab_label. `menu->select_tab`, when set, selects the tab whose
///   configSectionName (or k_development_tab_name) it is on this frame and is cleared. There is
///   no global Save.
///
///   A section tab shows its domain bar: a "config:" load combo (loading a name replaces that
///   domain's fields, makes it active, records it in `saved` and writes active.cfg; loading
///   "default" is allowed), a name field with the hint "new name (optional)" and a "save"
///   button. The save acts by domainSaveAction(resolveSaveAsName(field text, active name),
///   active name, domain, domain in unsavedDomains): k_write writes the domain under that name,
///   makes it active, records the domain in `saved` and writes active.cfg; k_prompt opens
///   save_prompt for that one domain; k_ignore does nothing. Then the extras: the hud tab shows
///   `hud_errors` (the last player hud-layout re-parse, main.cpp) as a "layout: N error(s)"
///   status line and `spectator_hud_errors` (the last spectator-layout re-parse) as a
///   "spectator layout: N error(s)" line, each followed by its errors' lines, a staleness hint
///   when the personal file looks older than render::defaultHudLines() (`hud_element_14`
///   missing, or one of the first 14 lines' `type=`/`name=` token differs from the current
///   default at the same index; only those two tokens are compared, so restyling or moving a
///   default element never trips it), and an "Edit in browser" button that sets
///   `*out_open_hud_browser` true the frame it is clicked (main.cpp spawns the process); the
///   loadouts tab shows `loadoutHintText(*config)` and an "Open loadout screen" button that sets
///   `*out_open_loadout_screen` true the frame it is clicked (main.cpp closes this menu and opens
///   the loadout screen as the N key does). Both out flags are false on every other call. Then
///   the line "(restart) fields take effect on the next start" when a shown field of the tab is
///   not fieldAppliesLive, then the field rows in a scrolling child: label, value widget, and
///   "(restart)" after the value for each field that is not fieldAppliesLive, in a column
///   reserved on every row so it never overlaps the value. Rows follow `fieldShownInMenu` and
///   `fieldMattersFor`; a tab with non-hidden fields all hidden by the tick shows "(advanced fields
///   hidden)", one with no non-hidden fields "(no fields yet)". A capture-widget rebind is reported
///   by feedConfigMenuEvent, since it lands on a later frame's event.
///
///   The development tab (session only, not saved): the time-scale slider over
///   [`k_time_scale_min_percent`, `k_time_scale_max_percent`] (each edit through
///   `withTimeScalePercent`, the pause state kept), a `paused` checkbox (`k_toggle_pause`) and a
///   `reset (100 %)` button (`k_reset`), all disabled with the line `local sessions only` when
///   `!time_scale_allowed`. Writes the edited value into `*time_scale`; the caller publishes a
///   change. `*time_scale` is untouched while the menu is closed.
///
///   The save prompt is a modal "Save as new config" (the text "This config is read-only. Name
///   for your changes to: <domains>", a name field, OK -> commitSaveAsPrompt,
///   Cancel -> close with nothing written, the in-memory edits kept); a rejection's error shows
///   under it. Quit confirm: a modal "Quit game" with quitConfirmText(menu->hosting,
///   unsavedDomains(*config, menu->saved)), "Quit" and "Cancel". `*out_quit_game` is set true on
///   the frame "Quit" is clicked, whatever is unsaved, and false on every other call (including
///   while closed); "Cancel" closes the modal, nothing else changes.
/// \pre out_open_hud_browser != nullptr; out_open_loadout_screen != nullptr;
///   time_scale != nullptr; out_quit_game != nullptr.
/// \todo ISSUE 26-09-30-06 Spectator HUD lists, config menu errors and hit-test size
bool drawConfigMenu(ConfigMenuState* menu, GameConfig* config,
                    std::vector<render::HudParseError> const& hud_errors,
                    std::vector<render::HudParseError> const& spectator_hud_errors,
                    bool* out_open_hud_browser, bool* out_open_loadout_screen,
                    TimeScale* time_scale, bool time_scale_allowed, bool* out_quit_game);

/// \brief The settings menu's `loadouts` section hint: "Raw loadout fields. Edit them in the
///   loadout screen (<key>)." where `<key>` is `config.bind_loadout_screen.primary`, or
///   "unbound" when that binding is empty.
/// \detail Pure; drawConfigMenu uses this for the real widget.
[[nodiscard]] std::string loadoutHintText(GameConfig const& config);

/// \brief Feeds one SDL event to an in-progress keybind capture. Key-down: Escape cancels,
///   Backspace clears the slot, any other key assigns its scancode name. Mouse-button-down assigns
///   the button name. Mouse-wheel: y > 0 (after SDL_MOUSEWHEEL_FLIPPED correction) assigns
///   "Mouse Wheel Up", y < 0 "Mouse Wheel Down", y == 0 is ignored (returns false, capture stays).
///   Returns true iff a binding was assigned or cleared; false when nothing is capturing or the
///   event is of another type.
bool feedConfigMenuEvent(ConfigMenuState* menu, GameConfig* config, SDL_Event const& event);

}  // namespace unbound::app
