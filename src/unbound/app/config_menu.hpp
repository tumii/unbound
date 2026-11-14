#pragma once

#include <SDL3/SDL.h>

#include <map>
#include <optional>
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
// localhost round-trip. Most graphics/server settings apply next launch
// -- input, player identity and master_volume_percent re-apply live.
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

/// \brief Whether an edit to this field takes effect in the running session or sound thread
///   with no restart.
/// \detail True for every field of the input, player, hud, sound and recording domains; in game
///   for color_scheme, the sixteen color_own_* / color_enemy_* keys, speed_unit, kill_cam,
///   auto_close_spawn_screen, first_person_tilt_percent and the five fov_* keys (view_mode, third_*
///   and spectator_* need a relaunch); in graphics for window_mode, suit_model, body_motion,
///   death_debris, glow_percent, self_view, vsync and max_render_fps (window size, render backend,
///   UI scale and mesh quality need a relaunch); in server for respawn_delay_s and
///   spawn_reservation_distance_m (local play and hosting; a joined client uses the host's value).
///   Everything else is restart-only. main.cpp republishes the volumes to the sound thread on
///   change; window_mode is re-applied to the live SDL_Window* and written back to the active
///   graphics config the moment it changes (app/window_mode_apply.hpp); the other live keys are
///   read off `config` where they are used. Pure; drawConfigMenu uses this to annotate individual
///   field rows.
[[nodiscard]] bool fieldAppliesLive(FieldDescriptor const& field);

/// \brief Whether drawConfigMenu draws `field`'s row: false for a hidden field; otherwise true
///   when `show_advanced`; otherwise true iff `!field.advanced` and `field.section` is neither
///   `k_hud` nor `k_loadouts` (the raw HUD and loadout lines have their own editors).
/// \detail Pure. Only the row is gated: the hud and loadouts sections' domain bar, status lines
///   and buttons are drawn regardless.
[[nodiscard]] bool fieldShownInMenu(FieldDescriptor const& field, bool show_advanced);

/// \brief Writes `config`'s fields for `domain` to `config_dir`'s `<name>.<domain>.cfg` file,
///   overwriting it (creating `config_dir` if needed).
/// \detail Domain-scoped: only that one domain's fields are serialized (game_config.hpp's
///   `serializeGameConfigDomain`), so it never disturbs another domain's saved file with the
///   same `name`. The in-game menu's "save as" and the tutorial's completion write
///   (main.cpp) both go through this.
/// \detail A protected `name` ("default") writes nothing and gives no signal (void): callers
///   gate on `isProtectedConfigName` / `domainSaveVerdict` first; main.cpp's tutorial saves only
///   run with a non-protected player set (`tutorial_config_name` is set only for one).
///   The shipped default config is read-only input.
void saveConfigDomain(std::string const& config_dir, ConfigSection domain, std::string const& name,
                      GameConfig const& config);

/// \brief What name a domain's "save as" click actually saves under: the typed save-as
///   text verbatim, or -- when it's empty -- the domain's currently active/selected config
///   name, so re-saving over the loaded config needs no retyping.
/// \detail Pure; drawDomainBar uses this for the real widget.
[[nodiscard]] std::string resolveSaveAsName(std::string_view save_as_text,
                                            std::string_view active_name);

/// \brief What a save of `domain` against the active name `active_name` does.
enum class DomainSaveVerdict {
    k_write,           ///< a non-protected name: write the domain to its active file
    k_skip_unchanged,  ///< the protected name and no change against default: write nothing
    k_needs_name,      ///< the protected name with a change: ask for a new name first
};

/// \brief k_write when !isProtectedConfigName(active_name); otherwise k_skip_unchanged when
///   !domainDiffers(domain, config, default_config), else k_needs_name. Pure.
[[nodiscard]] DomainSaveVerdict domainSaveVerdict(std::string_view active_name,
                                                  ConfigSection domain, GameConfig const& config,
                                                  GameConfig const& default_config);

/// \brief The domains, in allConfigSections() order, whose active name (a domain missing from
///   `active_selection` counts as "default") gives k_needs_name. Pure.
[[nodiscard]] std::vector<ConfigSection> changedProtectedDomains(
    std::map<ConfigSection, std::string> const& active_selection, GameConfig const& config,
    GameConfig const& default_config);

/// \brief The open "save as new config" prompt: which domains it saves, the typed name, and the
///   last rejection message (empty when none).
struct SaveAsPrompt {
    std::vector<ConfigSection> domains;
    std::string name;
    std::string error;
};

// Persistent state for the modal menu across frames: open/closed, each
// domain's active saved-config selection + discovered names (for the
// load/save-as controls), the per-domain "save as" text buffer, and which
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
};

/// \brief The quit confirm's text: "Quit the game?" when !hosting; "Quit the game?\nPlayers
///   connected to you will be dropped." when hosting. Pure.
[[nodiscard]] std::string quitConfirmText(bool hosting);

/// \brief Commits `menu->save_prompt`: rejects (sets its `error` non-empty, writes nothing,
///   returns false)
///   a name that fails isValidConfigName or is protected; otherwise writes each prompt domain of
///   `config` to `<name>.<domain>.cfg` under menu->config_dir, makes `name` those domains' active
///   selection, then writes every other domain whose domainSaveVerdict is k_write to its active
///   file (k_skip_unchanged ones, and k_needs_name ones not named by the prompt, are not
///   written), writes active.cfg, refreshes discovered_names, clears save_prompt and returns true.
/// \detail The active names of the k_write domains and the whole active.cfg it writes come from
///   `menu->active_selection` (the snapshot openConfigMenu took, plus this menu's own loads and
///   saves), never re-read from the file: a change to active.cfg made elsewhere (the browser
///   panel) while the menu is open is overwritten.
/// \pre menu->save_prompt has a value.
bool commitSaveAsPrompt(ConfigMenuState* menu, GameConfig const& config,
                        GameConfig const& default_config);

/// \brief Opens the menu: seeds active_selection/discovered_names from `config_dir`.
/// \detail Call once on the toggle-open edge, not every frame. Clears quit_confirm_open; hosting
///   is kept.
void openConfigMenu(ConfigMenuState* menu, std::string const& config_dir);

/// \brief Renders the modal window: every descriptor field grouped by ConfigSection, with a
///   per-domain load/save-as bar and a top-level Save (see below; game_config.hpp's
///   serializeGameConfigDomain). Edits write straight into
///   `config` via the descriptor member pointers. No-op (returns false) while closed. Returns
///   true when a domain LOAD replaced the input domain's bindings this frame, so the caller
///   re-resolves live bindings (see main.cpp's apply_bindings).
/// \detail `hud_errors` is the last hud-layout re-parse's errors (main.cpp), shown as the hud
///   domain's status line (empty = the whole layout parsed cleanly) -- a broken line is reported
///   here rather than blanking the HUD. `*out_open_hud_browser` is set true the frame the hud
///   domain's "Edit in browser" button is clicked (left false otherwise); the caller (main.cpp)
///   does the actual process spawn, since this module has no `platform` dependency of its own.
///   A capture-widget rebind is reported separately by feedConfigMenuEvent, since it lands on a
///   later frame's event, not during this render call. The hud domain also shows a staleness
///   hint when the personal file looks older than render::defaultHudLines(): either
///   `hud_element_14` is missing outright (a pre-crosshair-file layout), or one of the
///   first 14 default-seeded lines' `type=`/`name=` token no longer matches the current default
///   at the same index. Only `type`/`name` are compared, never the whole line or its
///   anchor/offset/color/size tokens, so repositioning or restyling a default element on
///   purpose never trips the hint -- only a schema line whose semantic identity changed does.
///   The `loadouts` section shows `loadoutHintText(*config)` above its
///   field rows plus an "Open loadout screen" button that sets `*out_open_loadout_screen` true the
///   frame it is clicked (left false otherwise) -- main.cpp closes this menu and opens the loadout
///   screen the same way the N key does (inert in a replay, and in a tutorial until its loadout
///   gate is open or it is completed). After the config sections it draws a closed-by-default
///   `development (this session only, not saved)` section: the time-scale
///   slider over [`k_time_scale_min_percent`, `k_time_scale_max_percent`] (each edit through
///   `withTimeScalePercent`, the pause state kept), a `paused` checkbox (`k_toggle_pause`) and a
///   `reset (100 %)` button (`k_reset`), all disabled, with the line `local sessions only` shown,
///   when `!time_scale_allowed`. Writes the edited value into `*time_scale`; the caller publishes
///   a change. `*time_scale` is untouched while the menu is closed. An "advanced options" checkbox
///   after Save edits `menu->show_advanced` (UI state only: never written to a config file, never
///   reset by `openConfigMenu`). Field rows follow `fieldShownInMenu`; the hud and loadouts
///   sections' domain bar, status lines and buttons always show. A section that has non-hidden
///   fields but whose rows are all hidden by the tick shows "(advanced fields hidden)"; a section
///   with no non-hidden fields at all shows "(no fields yet)".
///   Save: when changedProtectedDomains(...) against loadGameConfigNamedSet(config_dir,
///   "default") is non-empty it opens save_prompt for them and writes nothing; otherwise it
///   writes every k_write domain (k_skip_unchanged ones are not written) and active.cfg. A domain
///   bar's "save as" whose resolveSaveAsName result is protected opens save_prompt for that one
///   domain instead of writing; loading "default" from the combo stays allowed. The prompt is a
///   modal "Save as new config" (the text "The default config is read-only. Name for your
///   changes to: <domains>", a name field, OK -> commitSaveAsPrompt, Cancel -> close with nothing
///   written, the in-memory edits kept); a rejection's error shows under it.
///   Quit: a red "Quit game" button on its own row under the Save row opens a modal "Quit game"
///   with quitConfirmText(menu->hosting), "Quit" and "Cancel". `*out_quit_game` is set true on
///   the frame "Quit" is clicked and false on every other call (including while closed);
///   "Cancel" closes the modal, nothing else changes.
/// \pre out_open_hud_browser != nullptr; out_open_loadout_screen != nullptr;
///   time_scale != nullptr; out_quit_game != nullptr.
/// \todo ISSUE 26-09-30-06 Spectator HUD lists, config menu errors and hit-test size
bool drawConfigMenu(ConfigMenuState* menu, GameConfig* config,
                    std::vector<render::HudParseError> const& hud_errors,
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
