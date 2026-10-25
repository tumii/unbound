#include "src/unbound/serve/config_server.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/socket.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/serve/first_start.hpp"
#include "src/unbound/serve/info_page_html.hpp"
#include "src/unbound/serve/logo_svg.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/deployable_choice.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/shock.hpp"

namespace unbound {

std::string serverInfoText(ServerInfoData const& info) {
    std::ostringstream out;
    out << (serverFull(info) ? "full: " : "online: ") << info.server_name
        << "\nmap: " << info.map_name << "\nplayers: " << static_cast<int>(info.player_count) << "/"
        << static_cast<int>(info.max_players) << "\n";
    return out.str();
}

namespace {

constexpr std::size_t k_max_request_bytes = 128 * 1024;  // config text is tiny; be generous

/// \brief One "<key>: <message>" line per HUD grammar error of `config`'s player layout
///   (`hud_element_1..64`) and spectator layout (`spectator_element_1..64`), each set parsed with
///   render::parseHudLayout; "" when both parse cleanly.
std::string hudLayoutReport(GameConfig const& config) {
    std::string report;
    for (std::string_view const prefix :
         {std::string_view("hud_element_"), std::string_view("spectator_element_")}) {
        std::array<std::string, 64> lines;
        for (FieldDescriptor const& field : fieldDescriptors()) {
            if (field.section != ConfigSection::k_hud || !field.key.starts_with(prefix)) continue;
            auto const* string_field = std::get_if<StringField>(&field.spec);
            if (string_field == nullptr) continue;
            std::size_t const number =
                static_cast<std::size_t>(std::stoi(std::string(field.key.substr(prefix.size()))));
            if (number >= 1 && number <= lines.size()) {
                lines[number - 1] = config.*string_field->member;
            }
        }
        for (render::HudParseError const& error : render::parseHudLayout(lines).errors) {
            report += std::string(prefix) + std::to_string(error.line_index + 1) + ": " +
                      error.message + "\n";
        }
    }
    return report;
}

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string("ConfigServer: ") + what + ": " +
                             platform::lastSocketErrorText());
}

// The whole UI: tabs over the same `key = value` config text. Fields are
// placed and typed from GET /schema (player/serve/bindings get a dedicated
// tab by section; everything else, including keys the schema doesn't know
// yet, falls into settings), so config growth never loses fields. Bindings
// capture real key/mouse presses (KeyboardEvent.code -> SDL scancode name).
// ISSUE 26-09-07-15 Config panel page: boolean fields, 404s, advanced selector
char const* k_page = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><title>unbound</title>
<style>
body { background:#14141e; color:#dde; font-family:monospace; max-width:720px;
       margin:2em auto; padding:0 1em; }
h1 { font-size:1.3em; color:#8fd6a0; }
nav button { background:#20202e; color:#9ab; border:1px solid #334;
             padding:0.5em 1em; cursor:pointer; font-family:monospace; }
nav button.active { background:#2a5c3a; color:#dfe; }
.tab { display:none; padding:1em 0; }
.tab.active { display:block; }
.row { display:flex; align-items:center; margin:0.3em 0; }
.row.selected { outline: 1px solid #ffd866; }
.row.advanced { display:none; }
body.show-advanced .row.advanced { display:flex; }
label { flex:0 0 11em; color:#9ab; }
input, select { background:#20202e; color:#dde; border:1px solid #445;
        padding:0.3em 0.5em; font-family:monospace; }
.row input { flex:1; }
.cfgbar { display:flex; align-items:center; gap:0.4em; margin:0 0 1em 0;
          padding-bottom:0.6em; border-bottom:1px solid #334; }
.cfgbar label { flex:0 0 auto; color:#9ab; }
.cfgbar input { flex:0 1 10em; }
input[type=color] { flex:0 0 5em; padding:0.1em; height:2em; }
.bind { flex:0 0 11em; margin-right:0.4em; cursor:pointer; }
.bind.capturing { border-color:#8fd6a0; color:#8fd6a0; }
button.action { background:#2a5c3a; color:#dfe; border:0; padding:0.6em 1.4em;
         margin:1em 0.5em 0 0; font-family:monospace; font-size:1em; cursor:pointer; }
button.action:hover { background:#357a4b; }
button.small { background:#333; color:#dde; border:0; padding:0.3em 0.7em;
               cursor:pointer; font-family:monospace; }
#status { color:#caa54a; white-space:pre-wrap; }
p.dim { color:#778; }
.group-heading { color:#8fd6a0; margin:0.8em 0 0.2em 0; border-top:1px solid #334;
                  padding-top:0.6em; }
.group-heading:first-child { border-top:0; padding-top:0; }
.loadout-card { border:1px solid #334; border-radius:4px; padding:0.6em 0.8em; margin:0 0 0.8em 0; }
.loadout-columns { display:flex; gap:1.2em; align-items:flex-start; }
.loadout-left { flex:1 1 55%; min-width:0; }
.loadout-right { flex:1 1 45%; min-width:0; color:#9ab; }
.loadout-right div { margin:0.05em 0; }
.loadout-block { border-top:1px solid #334; margin-top:0.4em; padding-top:0.4em; }
.loadout-block:first-child { border-top:0; margin-top:0; padding-top:0; }
.loadout-right .warning { color:#ff4d4d; margin-top:0.4em; }
#form-hud { max-height:45vh; overflow-y:auto; }
#player-plate { position:fixed; top:0.8em; right:0.8em; padding:0.3em 0.9em; cursor:pointer;
                background:#20202e; border:2px solid #888; color:#fff; z-index:20; }
#player-menu { position:fixed; top:3em; right:0.8em; background:#20202e; border:1px solid #445;
               padding:0.5em; min-width:14em; display:none; z-index:20; }
#player-menu.open { display:block; }
#player-menu .entry { display:block; width:100%; text-align:left; margin:0.15em 0; }
#player-edit { display:none; margin-top:0.5em; }
#player-edit.open { display:block; }
#setup-wizard { position:fixed; inset:0; background:#14141ef2; display:none; z-index:30;
                overflow-y:auto; }
#setup-wizard.open { display:block; }
#setup-wizard .setup-box { max-width:640px; margin:4em auto; padding:1em 1.5em;
                           border:1px solid #334; background:#181826; }
.setup-step { display:none; }
.setup-step.active { display:block; }
button.action:disabled { background:#333; color:#778; cursor:not-allowed; }
#setup-resume { display:none; }
#logo { position:fixed; top:0.8em; left:0.8em; width:140px; z-index:10; }
#logo svg { display:block; width:100%; height:auto; }
#info-link { display:block; margin-top:0.4em; text-align:center; color:#8fd6a0;
             font-size:0.85em; text-decoration:none; border:1px solid #2a5c3a; padding:0.25em 0; }
#info-link:hover { background:#2a5c3a; color:#dfe; }
@media (max-width:1000px) { #logo { position:static; margin:0 0 1em 0; } }
</style></head>
<body>
<div id="logo"><!--__LOGO_SVG__--><a id="info-link" href="/info" target="_blank" rel="noopener">about unbound &#8599;</a></div>
<div id="player-plate" onclick="togglePlayerMenu()">no player</div>
<div id="player-menu">
<div id="player-menu-list"></div>
<button class="small entry" onclick="openSetupWizard()">New player&hellip;</button>
<button class="small entry" id="player-edit-open" onclick="openPlayerEdit()">Edit&hellip;</button>
<div id="player-edit">
<div class="row"><label>name</label><input id="player-edit-name"></div>
<div class="row"><label>suit colour</label><input type="color" id="player-edit-suit"></div>
<div class="row"><label>effect colour</label><input type="color" id="player-edit-effect"></div>
<button class="small" onclick="savePlayerEdit()">save</button>
</div>
</div>
<div id="setup-wizard"><div class="setup-box">
<h1>first-start setup</h1>
<div class="setup-step" id="setup-step-player">
<p>Who are you? Your name and colours go into your own config set.</p>
<div class="row"><label>name</label><input id="setup-name" maxlength="64"></div>
<div class="row"><label>suit colour</label><input type="color" id="setup-suit" value="#FFFFFF"></div>
<div class="row"><label>effect colour</label><input type="color" id="setup-effect" value="#00FFFF"></div>
<button class="action" onclick="setupPlayerNext()">Next</button>
</div>
<div class="setup-step" id="setup-step-display">
<p>Display: the HUD is fitted to the size you pick.</p>
<div class="row"><label>window mode</label><select id="setup-window-mode" onchange="setupDisplayModeChanged()">
<option value="windowed">windowed</option>
<option value="borderless" selected>borderless</option>
<option value="fullscreen">fullscreen</option>
</select></div>
<div class="row"><label>resolution</label><select id="setup-resolution">
<option value="1280x720" selected>1280x720</option>
<option value="1600x900">1600x900</option>
<option value="1920x1080">1920x1080</option>
<option value="2560x1440">2560x1440</option>
</select><span class="dim" id="setup-screen-size" style="margin-left:0.8em"></span></div>
<div class="row"><label>detail</label><select id="setup-detail">
<option value="low">low</option>
<option value="medium" selected>medium</option>
<option value="high">high</option>
</select></div>
<button class="action" onclick="setupDisplayNext()">Next</button>
</div>
<div class="setup-step" id="setup-step-keys">
<p>Keys. Simplified: right mouse jumps on the ground and jets in the air, Space skis and holds
an attach, no down-jet. Advanced: the default bindings.</p>
<button class="action" id="setup-keys-simplified" onclick="setupKeys('simplified')">Simplified</button>
<button class="action" id="setup-keys-advanced" onclick="setupKeys('advanced')">Advanced</button>
<button class="action" id="setup-keys-wizard" disabled>Guided setup (coming later)</button>
<button class="action" id="setup-keys-manual" onclick="setupKeysManual()">Manual</button>
</div>
<div class="setup-step" id="setup-step-tutorial">
<p>Play the tutorial now, or skip it?</p>
<button class="action" id="setup-tutorial-start" onclick="setupFinish('tutorial')">Tutorial</button>
<button class="action" id="setup-tutorial-skip" onclick="setupFinish('skip')">Skip</button>
</div>
<pre id="setup-status"></pre>
</div></div>
<nav>
<button data-tab="player">player</button>
<button data-tab="settings">settings</button>
<button data-tab="hud">hud</button>
<button data-tab="bindings">input</button>
<button data-tab="loadouts">loadouts</button>
<button data-tab="model">model</button>
<button data-tab="play">play</button>
<button data-tab="serve">serve</button>
<button data-tab="replays">replays</button>
</nav>
<label><input type="checkbox" id="advanced-toggle"> advanced options</label>

<div class="tab" id="tab-player"><div class="cfgbar" id="cfg-player"></div><div id="form-player"></div></div>
<div class="tab" id="tab-settings"><div class="cfgbar" id="cfg-graphics"></div><div id="form-settings"></div></div>
<div class="tab" id="tab-hud">
<div class="cfgbar" id="cfg-hud"></div>
<p class="dim" id="hud-help">One line per element (src/unbound/render/hud_layout.hpp's grammar): type, anchor,
pivot, offset, size, colours, per-type options. Click a box to highlight its row (and the other way
round); elements sharing `group=` move together; drag a box to move it (rewrites its `offset`);
`undo drag` reverts the last drag; the color pickers edit each `#RRGGBB[AA]` token in place.
Coordinates are logical pixels of a 1280x720 screen; the game scales them to the window.</p>
<button class="small" id="hud-kind-player" onclick="setHudLayoutKind('player')">player HUD</button>
<button class="small" id="hud-kind-spectator" onclick="setHudLayoutKind('spectator')">spectator HUD</button>
<button class="small" id="hud-kind-crosshair" onclick="setHudLayoutKind('crosshair')">crosshairs</button>
<button class="small" id="hud-undo" onclick="undoHudDrag()" disabled>undo drag (0)</button>
<canvas id="hud-preview" width="960" height="540" style="background:#0a0a12;border:1px solid #334;max-width:100%;cursor:move;"></canvas>
<div id="form-hud"></div>
<div id="crosshair-panel">
<div class="cfgbar" id="cfg-crosshair"></div>
<p class="dim">The crosshair lives in its own file (configs/&lt;name&gt;.crosshair.cfg), referenced
from the HUD layout's `type=crosshair file=&lt;name&gt;` line. Each row's `group=` selects which equipped
weapon draws it: `default`, `kind:&lt;projectile&gt;`, `family:&lt;weapon family&gt;` or
`weapon:&lt;weapon&gt;` -- the most specific group present wins (weapon &gt; family &gt; kind &gt;
default).</p>
<div class="row"><label>preview weapon</label><select id="crosshair-weapon"></select>
<label>zoom</label><select id="crosshair-zoom"><option>2</option><option selected>4</option><option>8</option></select>
<span id="crosshair-resolved" class="dim"></span></div>
<canvas id="crosshair-preview" width="384" height="384" style="background:#0a0a12;border:1px solid #334;"></canvas>
<div class="row"><label>add crosshair for</label><select id="crosshair-add-level"></select>
<button class="small" onclick="addCrosshairGroup()">add</button>
<button class="small" onclick="addCrosshairLine()">add line</button></div>
<div id="form-crosshair"></div>
</div>
</div>
<div class="tab" id="tab-bindings">
<div class="cfgbar" id="cfg-input"></div>
<p class="dim">Click a binding field, then press the key or mouse button
(Esc cancels, Backspace clears). Lower cm/360 = more sensitive.</p>
<div id="form-bindings"></div>
</div>
<div class="tab" id="tab-loadouts">
<div class="cfgbar" id="cfg-loadouts"></div>
<div id="form-loadouts"></div>
</div>
<div class="tab" id="tab-model">
<p class="dim">Renders one suit as the game draws it, standing on a grey plinth, through the
game's own renderer (needs a display). The camera points are millimetres in the suit's body
frame: right, forward (the suit's view direction), up, from its feet.</p>
<div class="row"><label>suit</label><select id="model-suit" onchange="modelSuitChanged()">
<option value="light">light</option><option value="medium" selected>medium</option><option value="heavy">heavy</option>
</select></div>
<div id="model-loadout-rows"></div>
<div class="row"><label>team</label><select id="model-team"></select></div>
<div class="row"><label>flag</label><select id="model-flag" onchange="renderModelLoadoutRows()"></select></div>
<div class="row"><label>suit model</label><select id="model-suit-model">
<option value="capsule">capsule</option><option value="body">body</option><option value="mesh" selected>mesh</option>
</select></div>
<div class="row"><label>mesh armour</label><select id="model-mesh-armor">
<option value="on" selected>on</option><option value="off">off</option>
</select></div>
<div class="row"><label>body colour</label><input type="color" id="model-body-color" value="#ffffff"></div>
<div class="row"><label>effect colour</label><input type="color" id="model-effect-color" value="#00ffff"></div>
<div class="row"><label>look yaw</label><input type="number" id="model-look-yaw" value="0" step="1"></div>
<div class="row"><label>look pitch</label><input type="number" id="model-look-pitch" value="0" min="-89" max="89" step="1"></div>
<div class="row"><label>camera at</label><input type="number" class="model-point" id="model-camera-at-0" value="0"><input type="number" class="model-point" id="model-camera-at-1" value="3500"><input type="number" class="model-point" id="model-camera-at-2" value="1600"></div>
<div class="row"><label>look at</label><input type="number" class="model-point" id="model-look-at-0" value="0"><input type="number" class="model-point" id="model-look-at-1" value="0"><input type="number" class="model-point" id="model-look-at-2" value="1500"></div>
<div class="row"><label>settle ms</label><input type="number" id="model-settle-ms" value="1000" min="0" max="5000" step="10"></div>
<div class="row"><label>camera</label>
<button class="small" onclick="modelPreset('front')">front</button>
<button class="small" onclick="modelPreset('back')">back</button>
<button class="small" onclick="modelPreset('right')">right</button>
<button class="small" onclick="modelPreset('left')">left</button>
<button class="small" onclick="modelPreset('top')">top</button>
<button class="small" onclick="modelPreset('three_quarter')">three-quarter</button>
</div>
<button class="action" id="model-render" onclick="renderModel()">Render</button>
<pre id="model-status" class="dim">pick the fields and press Render.</pre>
<img id="model-view" alt="" style="width:100%;aspect-ratio:16/9;background:#0a0a12;border:1px solid #334;display:block">
</div>
<div class="tab" id="tab-play">
<div class="row"><label>server address</label><input id="play-address" placeholder="192.168.0.10 or ip:port" oninput="serverFullLock = false; refreshPlayButtons()"></div>
<div class="row"><label></label><button class="small" onclick="queryServer()">query</button></div>
<pre id="play-info" class="dim">enter an address and query it.</pre>
<div class="row"><label></label><label><input type="checkbox" id="play-watch" onchange="toggleWatch()"> watch</label></div>
<canvas id="play-map" width="360" height="360" style="display:none"></canvas>
<button class="action" onclick="start('tutorial')">Start tutorial</button>
<button class="action" id="btn-play-local" onclick="start('local')">Play local</button>
<button class="action" id="btn-play-host" onclick="start('host')">Host &amp; play</button>
<button class="action" id="btn-play-connect" onclick="startConnect()">Connect</button>
<p class="dim" id="play-locked-note" style="display:none">finish the tutorial to unlock (player tab: tutorial_completed)</p>
<p class="dim" id="play-full-note" style="display:none">server full: Connect is off until a query finds a free slot</p>
</div>
<div class="tab" id="tab-serve">
<div class="cfgbar" id="cfg-server"></div>
<div id="form-serve"></div>
<p class="dim">Runs the dedicated headless server (no window, no local player)
with the map from the settings tab. Terminate it from the terminal.</p>
<button class="action" onclick="start('serve')">Run dedicated server</button>
</div>
<div class="tab" id="tab-replays">
<div class="row"><button class="small" onclick="loadReplays()">refresh</button><span class="dim" id="replays-dir" style="margin-left:0.8em"></span></div>
<table id="replays-table" style="border-collapse:collapse;width:100%;margin:0.6em 0"></table>
<pre id="replays-info" class="dim">click a replay to preview it.</pre>
<div id="replay-preview" style="display:none">
<canvas id="replay-map" width="360" height="360"></canvas>
<div class="row"><button class="small" id="replay-play" onclick="toggleReplayPlay()">&#9654;</button>
<input type="range" id="replay-slider" min="0" max="0" step="1" value="0" style="flex:1;margin:0 0.8em" oninput="requestReplayFrame()">
<span id="replay-time">0:00 / 0:00</span></div>
</div>
</div>

<button class="action" onclick="save()">Save</button>
<button class="small" onclick="quitPanel()">quit panel</button>
<button class="action" id="setup-resume" onclick="showSetupStep('setup-step-tutorial')">Finish setup</button>
<pre id="status"></pre>

<script>
// Domain -> tab id; a domain with no dedicated tab lands in settings, so
// future fields (and keys the schema doesn't know) are never lost.
const domainTab = { graphics: 'settings', input: 'bindings', player: 'player',
                     server: 'serve', hud: 'hud', loadouts: 'loadouts' };
function tabFor(section) { return domainTab[section] || 'settings'; }

let schema = { fields: [] };  // key -> {section, kind, min, max, choices, default}
let fieldsByKey = {};
let values = {};   // key -> value (bindings kept as raw "a, b" text)
let keyOrder = [];
// domain -> discovered names (from GET /configs)
let configsByDomain = {};
// domain -> the name currently loaded/saved-as
let activeSelection = {};
// domain -> serializeDomain(domain) as last loaded or saved
let loadedText = {};

function sdlName(e) {
  const c = e.code;
  if (c.startsWith('Key') && c.length === 4) return c.slice(3);
  if (c.startsWith('Digit')) return c.slice(5);
  if (/^F\d{1,2}$/.test(c)) return c;
  if (c.startsWith('Numpad')) return 'Keypad ' + c.slice(6);
  const map = { ArrowLeft:'Left', ArrowRight:'Right', ArrowUp:'Up', ArrowDown:'Down',
    ControlLeft:'Left Ctrl', ControlRight:'Right Ctrl', ShiftLeft:'Left Shift',
    ShiftRight:'Right Shift', AltLeft:'Left Alt', AltRight:'Right Alt',
    Space:'Space', Enter:'Return', Tab:'Tab', Backquote:'`', Minus:'-', Equal:'=',
    BracketLeft:'[', BracketRight:']', Backslash:'\\', Semicolon:';', Quote:"'",
    Comma:',', Period:'.', Slash:'/', Delete:'Delete', End:'End', Home:'Home',
    PageDown:'PageDown', PageUp:'PageUp', Insert:'Insert', CapsLock:'CapsLock' };
  return map[c] || null;
}
const mouseNames = ['Mouse Left', 'Mouse Middle', 'Mouse Right', 'Mouse X1', 'Mouse X2'];

function markAdvanced(row, field) {
  if (field && field.advanced) row.classList.add('advanced');
}

function makeRow(parent, field, key, value) {
  const row = document.createElement('div');
  row.className = 'row';
  markAdvanced(row, field);
  const label = document.createElement('label');
  label.textContent = key;
  row.append(label);
  const input = document.createElement('input');
  input.id = 'k_' + key;
  const kind = field ? field.kind : 'string';
  if (kind === 'color') {
    input.type = 'color';
  } else if (kind === 'int' || kind === 'double') {
    input.type = 'number';
    if (kind === 'double') input.step = 'any';
    if (field.min !== undefined) input.min = field.min;
    if (field.max !== undefined) input.max = field.max;
  } else {
    input.type = 'text';
  }
  input.value = value;
  input.oninput = () => { values[key] = input.value; };
  row.append(input);
  parent.append(row);
}

// -- HUD tab: one text row per hud_element_N line, a colour input + alpha
// slider per #RRGGBB[AA] token found in it, and a live preview canvas the row edits and drags
// both redraw. Mirrors src/unbound/render/hud_layout.hpp's grammar just enough for a box-level
// preview -- pixel-exact drawing is the C++ side's job (renderer_test), not this JS.
const k_hud_ref_w = 1280, k_hud_ref_h = 720;  // the preview's reference viewport (16:9)
const k_hud_color_re = /#([0-9a-fA-F]{6}([0-9a-fA-F]{2})?)/g;

function parseHudLineTokens(line) {
  const tokens = {};
  const re = /(\w+)=("([^"]*)"|[^\s]+)/g;
  let m;
  while ((m = re.exec(line)) !== null) tokens[m[1]] = m[3] !== undefined ? m[3] : m[2];
  return tokens.type ? tokens : null;
}

const k_hud_anchor_fraction = {
  'top-left': [0, 0], 'top': [0.5, 0], 'top-right': [1, 0],
  'left': [0, 0.5], 'center': [0.5, 0.5], 'right': [1, 0.5],
  'bottom-left': [0, 1], 'bottom': [0.5, 1], 'bottom-right': [1, 1],
};

// The `type=`s render/hud_layout.hpp derives their extent from at draw time (fps/ping/text/
// announce measured text, line/circle their own from/to/radius) rather than a `size=` token.
const k_hud_content_sized_types = new Set(['fps', 'ping', 'text', 'line', 'circle', 'announce']);
const k_hud_content_pad = 6;

// Colour reference: hud.cpp's naturalBarColor, copied by value (the preview has no C++ to read
// them from) -- a `color=` token still overrides. `arm` is naturalBarColor's own
// imColorForWeapon(weapon::k_default_arm_throw), i.e. render/visuals.hpp's weaponColor(an arm throwable).
const k_hud_bar_colors = {
  health: '#32E65A', shield: '#78DCFF', energy: '#2896FF', speed: '#50B4FF', arm: '#FF8C1A',
};

function hudAnchorPoint(tokens) {
  const anchorFrac = k_hud_anchor_fraction[tokens.anchor] || [0, 0];
  const offsetParts = (tokens.offset || '0,0').split(',').map(Number);
  return {x: anchorFrac[0] * k_hud_ref_w + (offsetParts[0] || 0),
          y: anchorFrac[1] * k_hud_ref_h + (offsetParts[1] || 0)};
}

function hudColorHex(tokens, key, fallbackHex) {
  return tokens[key] || fallbackHex;
}

function hudColorAlpha(hex) {
  const clean = hex.replace('#', '');
  return clean.length === 8 ? parseInt(clean.slice(6, 8), 16) : 255;
}

function hudColorRgba(hex) {
  const clean = hex.replace('#', '');
  const r = parseInt(clean.slice(0, 2), 16);
  const g = parseInt(clean.slice(2, 4), 16);
  const b = parseInt(clean.slice(4, 6), 16);
  return 'rgba(' + r + ',' + g + ',' + b + ',' + (hudColorAlpha(hex) / 255).toFixed(3) + ')';
}

// Same anchor+pivot+offset+size -> rect shape as resolveHudRect (render/hud_layout.hpp), for a
// type that carries an explicit `size=` token (panel/bar/weapons/chat/debug_vectors/keymap/
// minimap/score/compass).
function resolveHudRectPreview(tokens) {
  const anchor = hudAnchorPoint(tokens);
  const pivotFrac = k_hud_anchor_fraction[tokens.pivot || tokens.anchor] || [0, 0];
  let w = 0, h = 0;
  if (tokens.size) {
    const sizeParts = tokens.size.split(',').map(Number);
    w = sizeParts[0] || 0;
    h = sizeParts[1] || 0;
  }
  return { x: anchor.x - pivotFrac[0] * w, y: anchor.y - pivotFrac[1] * h, w, h };
}

// The rect a content-sized type actually draws in, in reference px: text/fps/ping measured with
// ctx.measureText at `font` px (default 16, fps/ping measuring their widest reading), line/circle
// the bounding box of their own from/to/radius around the anchor point, padded 6px each side --
// so the preview never falls back to a placeholder box for these.
function hudContentRect(ctx, tokens) {
  const anchor = hudAnchorPoint(tokens);
  if (tokens.type === 'line') {
    const fromParts = (tokens.from || '0,0').split(',').map(Number);
    const toParts = (tokens.to || '0,0').split(',').map(Number);
    const minX = Math.min(fromParts[0] || 0, toParts[0] || 0) - k_hud_content_pad;
    const maxX = Math.max(fromParts[0] || 0, toParts[0] || 0) + k_hud_content_pad;
    const minY = Math.min(fromParts[1] || 0, toParts[1] || 0) - k_hud_content_pad;
    const maxY = Math.max(fromParts[1] || 0, toParts[1] || 0) + k_hud_content_pad;
    return { x: anchor.x + minX, y: anchor.y + minY, w: maxX - minX, h: maxY - minY };
  }
  if (tokens.type === 'circle') {
    const r = (Number(tokens.radius) || 0) + k_hud_content_pad;
    return { x: anchor.x - r, y: anchor.y - r, w: r * 2, h: r * 2 };
  }
  const fontPx = Number(tokens.font) || 16;
  const sample = tokens.type === 'fps' ? '999 fps' : tokens.type === 'ping' ? '999 ms' :
                 tokens.type === 'announce' ? 'the flag was taken by player' :
                 (tokens.text || '');
  ctx.font = fontPx + 'px monospace';
  const w = ctx.measureText(sample).width;
  const h = fontPx;
  const pivotFrac = k_hud_anchor_fraction[tokens.pivot || tokens.anchor] || [0, 0];
  return { x: anchor.x - pivotFrac[0] * w, y: anchor.y - pivotFrac[1] * h, w, h };
}

// One entry per non-empty, parsing HUD line, in field order -- the preview's whole model (drawing,
// hit-testing, selection and group-drag membership all read this SAME rect, so a line/circle's hit
// box is its true bounding box, never a placeholder).
// A `crosshair` element has no from/to/radius/size of its own -- its hit/draw box is a fixed
// 24x24 reference-px square centred on its resolved anchor point (an engineering choice: big
// enough to click, small enough to look like the tiny crosshair it stands in for).
const k_hud_crosshair_marker_px = 24;

// Which of the hud domain's two 64-line layouts the rows and the preview show
// -- 'player' (hud_element_N) or 'spectator' (spectator_element_N) -- or 'crosshair', the
// crosshair editor alone (no HUD elements, no drag).
let hudLayoutKind = 'player';

function hudLayoutKindOf(key) {
  return key.startsWith('spectator_element_') ? 'spectator' : 'player';
}

// Shows only the current kind's editor: a HUD kind shows the HUD file bar, the HUD help text, the
// preview, the undo button and that layout's rows and hides the crosshair panel; 'crosshair' shows only the crosshair panel. Marks
// the active switch button.
function applyHudLayoutKind() {
  const crosshair = hudLayoutKind === 'crosshair';
  for (const id of ['cfg-hud', 'hud-help', 'hud-preview', 'hud-undo', 'form-hud']) {
    const el = document.getElementById(id);
    if (el) el.style.display = crosshair ? 'none' : '';
  }
  const panel = document.getElementById('crosshair-panel');
  if (panel) panel.style.display = crosshair ? '' : 'none';
  document.querySelectorAll('#form-hud .row').forEach(row => {
    const key = row.id.startsWith('row_') ? row.id.slice(4) : '';
    row.style.display = hudLayoutKindOf(key) === hudLayoutKind ? '' : 'none';
  });
  for (const kind of ['player', 'spectator', 'crosshair']) {
    const button = document.getElementById('hud-kind-' + kind);
    if (button) button.disabled = kind === hudLayoutKind;
  }
}

function setHudLayoutKind(kind) {
  hudLayoutKind = kind;
  hudResetUndoAndSelection();
  applyHudLayoutKind();
  renderHudPreview();
}

function hudElementsFromValues(ctx) {
  const elements = [];
  if (hudLayoutKind === 'crosshair') return elements;
  for (const field of fieldsForDomain('hud')) {
    if (hudLayoutKindOf(field.key) !== hudLayoutKind) continue;
    const line = (values[field.key] || '').trim();
    if (!line) continue;
    const tokens = parseHudLineTokens(line);
    if (!tokens) continue;
    let rect;
    if (tokens.type === 'crosshair') {
      const anchor = hudAnchorPoint(tokens);
      const half = k_hud_crosshair_marker_px / 2;
      rect = {x: anchor.x - half, y: anchor.y - half,
              w: k_hud_crosshair_marker_px, h: k_hud_crosshair_marker_px};
    } else if (k_hud_content_sized_types.has(tokens.type)) {
      rect = hudContentRect(ctx, tokens);
    } else {
      rect = resolveHudRectPreview(tokens);
    }
    elements.push({key: field.key, tokens, rect, hit: rect,
                   name: tokens.name || '', group: tokens.group || '',
                   enabled: tokens.enabled !== '0'});
  }
  return elements;
}

// -- crosshair panel: the crosshair lives in its own file, edited as
// `xh_<i>` rows (never part of `keyOrder`/`serializeDomain`, so a plain Save never touches them --
// they are saved separately through crosshairSaveAs). `crosshairRowCount` rows, `values['xh_' + i]`
// each, mirror render/hud_layout.hpp's parseCrosshairFile/crosshairCandidates/resolveCrosshairGroup
// closely enough for a preview (pixel-exact drawing stays the C++ side's job).
let crosshairName = 'default';
let crosshairNames = ['default'];
let crosshairSelectors = { weapons: [] };
let crosshairRowCount = 0;

// The cascade for `weaponToken` ('' = no body): weapon: -> family: -> kind: (only when the
// selector entry's kind isn't null) -> default. Mirrors crosshairCandidates (hud_layout.hpp).
function crosshairCandidatesFor(weaponToken) {
  if (!weaponToken) return ['default'];
  const w = crosshairSelectors.weapons.find(x => x.token === weaponToken);
  if (!w) return ['default'];
  const candidates = ['weapon:' + w.token, 'family:' + w.family];
  if (w.kind !== null && w.kind !== undefined) candidates.push('kind:' + w.kind);
  candidates.push('default');
  return candidates;
}

// One parsed entry per non-empty, non-comment `xh_<i>` row, in row order -- comments/blanks (and
// any row that fails to tokenize) are skipped, same as parseCrosshairFile.
function crosshairParsedElements() {
  const elements = [];
  for (let i = 0; i < crosshairRowCount; i++) {
    const key = 'xh_' + i;
    const line = (values[key] || '').trim();
    if (!line || line.startsWith('#')) continue;
    const tokens = parseHudLineTokens(line);
    if (!tokens) continue;
    elements.push({key, tokens, group: tokens.group || '', enabled: tokens.enabled !== '0'});
  }
  return elements;
}

// Mirrors resolveCrosshairGroup: the first candidate at least one ENABLED element carries; '' when
// none does.
function crosshairResolvedGroup(elements, weaponToken) {
  for (const candidate of crosshairCandidatesFor(weaponToken)) {
    if (elements.some(el => el.enabled && el.group === candidate)) return candidate;
  }
  return '';
}

// Shared by the main 16:9 preview's crosshair marker and the zoomed panel canvas: draws every
// enabled element of `elements` whose group is `group`, each shape's own `offset=` (default 0,0)
// re-based onto `(originX, originY)` -- the SAME line/circle/text drawing the ordinary HUD preview
// uses, scaled by `scale`. `selectedKey` (or null) re-strokes that one row's shape in `#FFD866`.
function drawCrosshairShapes(ctx, elements, group, originX, originY, scale, selectedKey) {
  for (const el of elements) {
    if (!el.enabled || el.group !== group) continue;
    const t = el.tokens;
    const offsetParts = (t.offset || '0,0').split(',').map(Number);
    const ox = originX + (offsetParts[0] || 0) * scale;
    const oy = originY + (offsetParts[1] || 0) * scale;
    const selectedColor = '#FFD866';
    if (t.type === 'line') {
      const fromParts = (t.from || '0,0').split(',').map(Number);
      const toParts = (t.to || '0,0').split(',').map(Number);
      ctx.strokeStyle = el.key === selectedKey ? selectedColor
                                                : hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
      ctx.lineWidth = Math.max(1, (Number(t.thickness) || 1) * scale);
      ctx.beginPath();
      ctx.moveTo(ox + (fromParts[0] || 0) * scale, oy + (fromParts[1] || 0) * scale);
      ctx.lineTo(ox + (toParts[0] || 0) * scale, oy + (toParts[1] || 0) * scale);
      ctx.stroke();
    } else if (t.type === 'circle') {
      const radius = (Number(t.radius) || 0) * scale;
      const fillHex = hudColorHex(t, 'fill', '#00000000');
      if (hudColorAlpha(fillHex) > 0) {
        ctx.fillStyle = hudColorRgba(fillHex);
        ctx.beginPath();
        ctx.arc(ox, oy, radius, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.strokeStyle = el.key === selectedKey ? selectedColor
                                                : hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
      ctx.lineWidth = Math.max(1, (Number(t.border) || 0) * scale);
      ctx.beginPath();
      ctx.arc(ox, oy, radius, 0, Math.PI * 2);
      ctx.stroke();
    } else if (t.type === 'text') {
      ctx.fillStyle = el.key === selectedKey ? selectedColor
                                              : hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
      ctx.font = ((Number(t.font) || 16) * scale) + 'px monospace';
      ctx.textBaseline = 'top';
      ctx.fillText(t.text || '', ox, oy);
    }
  }
}

let hudElements = [];  // rebuilt every renderHudPreview() call
let hudSelectedKey = null;

function renderHudPreview() {
  const canvas = document.getElementById('hud-preview');
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  const scale = canvas.width / k_hud_ref_w;
  ctx.clearRect(0, 0, canvas.width, canvas.height);
  hudElements = hudElementsFromValues(ctx);
  const selected = hudElements.find(el => el.key === hudSelectedKey);
  const selectedGroup = selected && selected.group ? selected.group : null;
  for (const el of hudElements) {
    if (!el.enabled) continue;
    const t = el.tokens, r = el.rect;
    const px = r.x * scale, py = r.y * scale, pw = r.w * scale, ph = r.h * scale;
    if (t.type === 'line') {
      const anchor = hudAnchorPoint(t);
      const fromParts = (t.from || '0,0').split(',').map(Number);
      const toParts = (t.to || '0,0').split(',').map(Number);
      ctx.strokeStyle = hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
      ctx.lineWidth = Math.max(1, (Number(t.thickness) || 1) * scale);
      ctx.beginPath();
      ctx.moveTo((anchor.x + (fromParts[0] || 0)) * scale, (anchor.y + (fromParts[1] || 0)) * scale);
      ctx.lineTo((anchor.x + (toParts[0] || 0)) * scale, (anchor.y + (toParts[1] || 0)) * scale);
      ctx.stroke();
    } else if (t.type === 'circle') {
      const anchor = hudAnchorPoint(t);
      const radius = (Number(t.radius) || 0) * scale;
      const fillHex = hudColorHex(t, 'fill', '#00000000');
      if (hudColorAlpha(fillHex) > 0) {
        ctx.fillStyle = hudColorRgba(fillHex);
        ctx.beginPath();
        ctx.arc(anchor.x * scale, anchor.y * scale, radius, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.strokeStyle = hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
      ctx.lineWidth = Math.max(1, (Number(t.border) || 0) * scale);
      ctx.beginPath();
      ctx.arc(anchor.x * scale, anchor.y * scale, radius, 0, Math.PI * 2);
      ctx.stroke();
    } else if (t.type === 'text') {
      const bgHex = hudColorHex(t, 'bg', '#00000000');
      if (hudColorAlpha(bgHex) > 0) {
        ctx.fillStyle = hudColorRgba(bgHex);
        ctx.fillRect(px, py, pw, ph);
      }
      ctx.fillStyle = hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
      ctx.font = ((Number(t.font) || 16) * scale) + 'px monospace';
      ctx.textBaseline = 'top';
      ctx.fillText(t.text || '', px, py);
    } else if (t.type === 'fps' || t.type === 'ping') {
      ctx.fillStyle = hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
      ctx.font = ((Number(t.font) || 16) * scale) + 'px monospace';
      ctx.textBaseline = 'top';
      ctx.fillText(t.type === 'fps' ? '60 fps' : '-- ms', px, py);
    } else if (t.type === 'bar') {
      ctx.fillStyle = 'rgba(143, 214, 160, 0.12)';
      ctx.fillRect(px, py, pw, ph);
      ctx.strokeStyle = '#8fd6a0';
      ctx.strokeRect(px, py, pw, ph);
      ctx.fillStyle = hudColorRgba(hudColorHex(t, 'color', k_hud_bar_colors[t.stat] || '#8fd6a0'));
      const fillFrac = 0.6;
      if (t.orientation === 'v') ctx.fillRect(px, py + ph * (1 - fillFrac), pw, ph * fillFrac);
      else ctx.fillRect(px, py, pw * fillFrac, ph);
    } else if (t.type === 'panel') {
      const bgHex = hudColorHex(t, 'bg', '#00000000');
      if (hudColorAlpha(bgHex) > 0) {
        ctx.fillStyle = hudColorRgba(bgHex);
        ctx.fillRect(px, py, pw, ph);
      }
      const borderPx = Number(t.border) || 0;
      if (borderPx > 0) {
        ctx.strokeStyle = hudColorRgba(hudColorHex(t, 'color', '#FFFFFFFF'));
        ctx.lineWidth = Math.max(1, borderPx * scale);
        ctx.strokeRect(px, py, pw, ph);
      }
    } else if (t.type === 'crosshair') {
      if (t.file === crosshairName) {
        const anchor = hudAnchorPoint(t);
        const weaponToken = document.getElementById('crosshair-weapon')
            ? document.getElementById('crosshair-weapon').value : '';
        const crosshairElements = crosshairParsedElements();
        const group = crosshairResolvedGroup(crosshairElements, weaponToken);
        drawCrosshairShapes(ctx, crosshairElements, group, anchor.x * scale, anchor.y * scale,
                            scale, null);
      } else {
        ctx.strokeStyle = '#8fd6a0';
        ctx.setLineDash([4, 3]);
        ctx.strokeRect(px, py, pw, ph);
        ctx.setLineDash([]);
      }
    } else {
      ctx.fillStyle = 'rgba(143, 214, 160, 0.15)';
      ctx.fillRect(px, py, pw, ph);
      ctx.strokeStyle = '#8fd6a0';
      ctx.strokeRect(px, py, pw, ph);
    }

    if (el.key === hudSelectedKey) {
      ctx.strokeStyle = '#FFD866';
      ctx.lineWidth = 2;
      ctx.strokeRect(px, py, pw, ph);
    } else if (selectedGroup && el.group === selectedGroup) {
      ctx.strokeStyle = 'rgba(255, 216, 102, 0.5)';
      ctx.lineWidth = 2;
      ctx.strokeRect(px, py, pw, ph);
    }

    const label = t.type === 'crosshair' ? ('crosshair ' + (t.file || ''))
                : el.name || (t.type === 'bar' && t.stat ? t.type + ' ' + t.stat : t.type);
    ctx.fillStyle = '#dde';
    ctx.font = '10px monospace';
    ctx.fillText(label, px + 2, py + 10);
  }
  renderCrosshairPreview();
}

// Highlights `key`'s row (or none, for null) and its preview box; `fromPreview` brings the row
// into view (a click on the row itself is already visible): a HUD row through revealHudRow, which
// scrolls only the rows box, any other row (the crosshair editor's) through scrollIntoView.
function selectHudElement(key, fromPreview) {
  hudSelectedKey = key;
  document.querySelectorAll('.row.selected').forEach(el => el.classList.remove('selected'));
  if (key !== null) {
    const row = document.getElementById('row_' + key);
    if (row) {
      row.classList.add('selected');
      if (fromPreview) {
        if (row.closest('#form-hud')) revealHudRow(key);
        else row.scrollIntoView({block: 'nearest'});
      }
    }
  }
  renderHudPreview();
}

// Scrolls the #form-hud box (and nothing else: never the window, so the preview canvas stays put)
// just far enough that `key`'s row is inside it; a no-op when it already is or the row is absent.
function revealHudRow(key) {
  const form = document.getElementById('form-hud');
  const row = document.getElementById('row_' + key);
  if (!form || !row) return;
  const formBox = form.getBoundingClientRect();
  const rowBox = row.getBoundingClientRect();
  if (rowBox.top < formBox.top) {
    form.scrollTop += rowBox.top - formBox.top;
  } else if (rowBox.bottom > formBox.bottom) {
    form.scrollTop += rowBox.bottom - formBox.bottom;
  }
}

// Canvas-px (as displayed, possibly CSS-scaled) -> the preview's reference viewport px.
function hudPreviewRefPos(canvas, event) {
  const bounds = canvas.getBoundingClientRect();
  const toRef = k_hud_ref_w / bounds.width;
  return {x: (event.clientX - bounds.left) * toRef, y: (event.clientY - bounds.top) * toRef};
}

let hudDrag = null;
const k_hud_undo_max = 32;
let hudUndoStack = [];  // [{entries: [{key, before}]}], most recent last

function hudUpdateUndoButton() {
  const button = document.getElementById('hud-undo');
  if (!button) return;
  button.textContent = 'undo drag (' + hudUndoStack.length + ')';
  button.disabled = hudUndoStack.length === 0;
}

function hudResetUndoAndSelection() {
  hudUndoStack = [];
  hudSelectedKey = null;
  hudUpdateUndoButton();
}

function setupHudPreviewDrag() {
  const canvas = document.getElementById('hud-preview');
  if (!canvas || canvas.dataset.hudDragWired) return;
  canvas.dataset.hudDragWired = '1';
  canvas.addEventListener('mousedown', (event) => {
    const pos = hudPreviewRefPos(canvas, event);
    let hit = null;
    for (let i = hudElements.length - 1; i >= 0; i--) {
      const el = hudElements[i];
      if (!el.enabled) continue;
      const r = el.hit;
      if (pos.x < r.x || pos.x > r.x + r.w || pos.y < r.y || pos.y > r.y + r.h) continue;
      hit = el;
      break;
    }
    if (!hit) {
      selectHudElement(null, true);
      return;
    }
    selectHudElement(hit.key, false);
    const members = hit.group ? hudElements.filter(el => el.group === hit.group) : [hit];
    const startEntries = members.map(m => ({key: m.key, before: values[m.key] || ''}));
    const memberOffsets = {};
    for (const m of members) {
      const parts = (m.tokens.offset || '0,0').split(',').map(Number);
      memberOffsets[m.key] = {x: parts[0] || 0, y: parts[1] || 0};
    }
    hudDrag = {key: hit.key, members, startX: pos.x, startY: pos.y, memberOffsets, startEntries,
               moved: false};
  });
  canvas.addEventListener('mousemove', (event) => {
    if (!hudDrag) return;
    const pos = hudPreviewRefPos(canvas, event);
    const dx = Math.round(pos.x - hudDrag.startX);
    const dy = Math.round(pos.y - hudDrag.startY);
    if (dx !== 0 || dy !== 0) hudDrag.moved = true;
    for (const m of hudDrag.members) {
      const start = hudDrag.memberOffsets[m.key];
      const rewritten = (values[m.key] || '')
          .replace(/offset=[^\s]+/, 'offset=' + (start.x + dx) + ',' + (start.y + dy));
      values[m.key] = rewritten;
      const input = document.getElementById('k_' + m.key);
      if (input) input.value = rewritten;
    }
    renderHudPreview();
  });
  window.addEventListener('mouseup', () => {
    if (hudDrag === null) return;
    if (hudDrag.moved) {
      hudUndoStack.push({entries: hudDrag.startEntries});
      if (hudUndoStack.length > k_hud_undo_max) hudUndoStack.shift();
      hudUpdateUndoButton();
    } else {
      revealHudRow(hudDrag.key);
    }
    hudDrag = null;
    renderHudPreview();
  });
}

// Pops the most recent drag's snapshot back into `values`/the row inputs; a no-op with nothing to
// undo (the button is disabled in that state, but the handler stays safe either way).
function undoHudDrag() {
  const entry = hudUndoStack.pop();
  if (!entry) return;
  for (const e of entry.entries) {
    values[e.key] = e.before;
    const input = document.getElementById('k_' + e.key);
    if (input) input.value = e.before;
  }
  hudUpdateUndoButton();
  renderHudPreview();
}

// One text row (the whole grammar line) plus a colour input + alpha slider per #RRGGBB[AA] token
// the line currently contains -- editing either rewrites just that token's substring in place.
function makeHudRow(parent, field, key, value) {
  const row = document.createElement('div');
  row.className = 'row';
  row.id = 'row_' + key;
  const label = document.createElement('label');
  label.textContent = key;
  row.append(label);
  const input = document.createElement('input');
  input.type = 'text';
  input.id = 'k_' + key;
  input.value = value;
  input.oninput = () => { values[key] = input.value; renderHudPreview(); };
  input.onfocus = () => selectHudElement(key);
  row.append(input);

  let matchIndex = -1;
  let match;
  k_hud_color_re.lastIndex = 0;
  while ((match = k_hud_color_re.exec(value)) !== null) {
    matchIndex++;
    const thisIndex = matchIndex;
    const hex = match[1];
    const colorInput = document.createElement('input');
    colorInput.type = 'color';
    colorInput.value = '#' + hex.slice(0, 6);
    const alphaInput = document.createElement('input');
    alphaInput.type = 'range';
    alphaInput.min = '0';
    alphaInput.max = '255';
    alphaInput.value = hex.length === 8 ? String(parseInt(hex.slice(6, 8), 16)) : '255';
    alphaInput.style.width = '4em';
    const commit = () => {
      const alphaHex = Number(alphaInput.value).toString(16).padStart(2, '0');
      const newToken = '#' + colorInput.value.slice(1).toUpperCase() + alphaHex.toUpperCase();
      let seen = -1;
      const rewritten = input.value.replace(k_hud_color_re, (whole) => {
        seen++;
        return seen === thisIndex ? newToken : whole;
      });
      input.value = rewritten;
      values[key] = rewritten;
      renderHudPreview();
    };
    colorInput.oninput = commit;
    alphaInput.oninput = commit;
    row.append(colorInput);
    row.append(alphaInput);
  }
  parent.append(row);
}

// One makeHudRow per `xh_<i>` row, i in [0, crosshairRowCount) -- `values['xh_<i>']` is the row's
// own source of truth, set by crosshairLoad/addCrosshairGroup/addCrosshairLine before this runs.
function renderCrosshairForm() {
  const parent = document.getElementById('form-crosshair');
  if (!parent) return;
  parent.innerHTML = '';
  for (let i = 0; i < crosshairRowCount; i++) {
    const key = 'xh_' + i;
    makeHudRow(parent, null, key, values[key] || '');
  }
}

// GET /crosshairs: the discovered crosshair names, "default" always among them.
async function loadCrosshairsList() {
  crosshairNames = await (await fetch('/crosshairs')).json();
}

// GET /crosshair_selectors: fills the "preview weapon" select (plus a leading "(no body)" entry,
// mirroring crosshairCandidates(std::nullopt) => {"default"}) and, once a weapon is chosen, the
// "add crosshair for" level select.
async function loadCrosshairSelectors() {
  crosshairSelectors = await (await fetch('/crosshair_selectors')).json();
  const weaponSelect = document.getElementById('crosshair-weapon');
  if (weaponSelect) {
    weaponSelect.innerHTML = '';
    const noBody = document.createElement('option');
    noBody.value = '';
    noBody.textContent = '(no body)';
    weaponSelect.append(noBody);
    for (const w of crosshairSelectors.weapons) {
      const option = document.createElement('option');
      option.value = w.token;
      option.textContent = w.name;
      weaponSelect.append(option);
    }
    weaponSelect.onchange = () => { populateCrosshairAddLevelSelect(); renderHudPreview(); };
  }
  const zoomSelect = document.getElementById('crosshair-zoom');
  if (zoomSelect) zoomSelect.onchange = () => renderHudPreview();
  populateCrosshairAddLevelSelect();
}

// "add crosshair for" options for the currently chosen preview weapon: weapon:<token>,
// family:<family>, kind:<kind> (omitted when null) -- crosshairCandidates minus "default" (a
// "default" group needs no add button; addCrosshairLine covers it).
function populateCrosshairAddLevelSelect() {
  const levelSelect = document.getElementById('crosshair-add-level');
  const weaponSelect = document.getElementById('crosshair-weapon');
  if (!levelSelect) return;
  levelSelect.innerHTML = '';
  const weaponToken = weaponSelect ? weaponSelect.value : '';
  const w = crosshairSelectors.weapons.find(x => x.token === weaponToken);
  if (!w) return;
  const options = ['weapon:' + w.token, 'family:' + w.family];
  if (w.kind !== null && w.kind !== undefined) options.push('kind:' + w.kind);
  for (const opt of options) {
    const option = document.createElement('option');
    option.value = opt;
    option.textContent = opt;
    levelSelect.append(option);
  }
}

// Same shape as renderCfgBar, for the crosshair file's own file-select + save-as (crosshairs are
// not a config domain, so this stays a separate small bar rather than reusing renderCfgBar).
function renderCrosshairCfgBar() {
  const bar = document.getElementById('cfg-crosshair');
  if (!bar) return;
  bar.innerHTML = '';
  const label = document.createElement('label');
  label.textContent = 'crosshair file';
  bar.append(label);
  const select = document.createElement('select');
  for (const name of crosshairNames) {
    const option = document.createElement('option');
    option.value = name;
    option.textContent = name;
    if (name === crosshairName) option.selected = true;
    select.append(option);
  }
  select.onchange = () => crosshairLoad(select.value);
  bar.append(select);
  const nameInput = document.createElement('input');
  nameInput.placeholder = 'save as name';
  bar.append(nameInput);
  const saveAsButton = document.createElement('button');
  saveAsButton.className = 'small';
  saveAsButton.textContent = 'save as';
  saveAsButton.onclick = () => crosshairSaveAs(nameInput.value.trim());
  bar.append(saveAsButton);
}

// Loads `name`'s crosshair file: one `values['xh_<i>']` per line (comments/blanks included, so a
// save round-trips the file byte-for-byte except edited rows), a trailing blank line from the
// file's own final newline dropped.
async function crosshairLoad(name) {
  const r = await fetch('/crosshairs/' + name);
  if (!r.ok) {
    document.getElementById('status').textContent = 'load failed: ' + await r.text();
    return;
  }
  const text = await r.text();
  const lines = text.split('\n');
  while (lines.length > 0 && lines[lines.length - 1].trim() === '') lines.pop();
  crosshairRowCount = lines.length;
  for (let i = 0; i < lines.length; i++) values['xh_' + i] = lines[i];
  crosshairName = name;
  renderCrosshairForm();
  renderHudPreview();
}

async function crosshairSaveAs(name) {
  if (!name) {
    document.getElementById('status').textContent = 'enter a name first';
    return;
  }
  const lines = [];
  for (let i = 0; i < crosshairRowCount; i++) lines.push(values['xh_' + i] || '');
  while (lines.length > 0 && lines[lines.length - 1].trim() === '') lines.pop();
  const r = await fetch('/crosshairs/' + name, { method: 'POST', body: lines.join('\n') + '\n' });
  document.getElementById('status').textContent = await r.text();
  if (r.ok) {
    crosshairName = name;
    await loadCrosshairsList();
    renderCrosshairCfgBar();
    renderHudPreview();
  }
}

// Appends a copy of every `group=default` row (or, when none exist, the four shipped default
// arms) with `group=` rewritten to the "add crosshair for" selector.
function addCrosshairGroup() {
  const levelSelect = document.getElementById('crosshair-add-level');
  if (!levelSelect || !levelSelect.value) return;
  const selector = levelSelect.value;
  const defaults = crosshairParsedElements().filter(el => el.group === 'default');
  const sourceLines = defaults.length > 0 ? defaults.map(el => values[el.key]) : [
    'type=line name=left group=default anchor=center offset=0,0 color=#EBEBEBDC from=-11,0 to=-3,0 thickness=1.5',
    'type=line name=right group=default anchor=center offset=0,0 color=#EBEBEBDC from=3,0 to=11,0 thickness=1.5',
    'type=line name=top group=default anchor=center offset=0,0 color=#EBEBEBDC from=0,-11 to=0,-3 thickness=1.5',
    'type=line name=bottom group=default anchor=center offset=0,0 color=#EBEBEBDC from=0,3 to=0,11 thickness=1.5',
  ];
  for (const line of sourceLines) {
    values['xh_' + crosshairRowCount] = line.replace(/group=[^\s]+/, 'group=' + selector);
    crosshairRowCount++;
  }
  renderCrosshairForm();
  renderHudPreview();
}

function addCrosshairLine() {
  values['xh_' + crosshairRowCount] =
      'type=line group=default anchor=center offset=0,0 from=-11,0 to=-3,0 thickness=1.5 color=#EBEBEBDC';
  crosshairRowCount++;
  renderCrosshairForm();
  renderHudPreview();
}

// Point-to-segment distance, in the same (already-scaled) px space as the click and the shapes --
// setupCrosshairPreviewClick's own line hit test.
function distToSegment(px, py, x1, y1, x2, y2) {
  const dx = x2 - x1, dy = y2 - y1;
  const lengthSq = dx * dx + dy * dy;
  let t = lengthSq === 0 ? 0 : ((px - x1) * dx + (py - y1) * dy) / lengthSq;
  t = Math.max(0, Math.min(1, t));
  return Math.hypot(px - (x1 + t * dx), py - (y1 + t * dy));
}

// The zoomed crosshair viewer: background, a faint 10-reference-px grid, a centre cross, then the
// resolved group's shapes at zoom scale (drawCrosshairShapes, same drawer the main preview uses),
// and the "resolved: ..." label.
function renderCrosshairPreview() {
  const canvas = document.getElementById('crosshair-preview');
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  ctx.fillStyle = '#0a0a12';
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  const zoomSelect = document.getElementById('crosshair-zoom');
  const zoom = zoomSelect ? (Number(zoomSelect.value) || 4) : 4;
  const cx = canvas.width / 2, cy = canvas.height / 2;
  const gridStep = 10 * zoom;
  ctx.strokeStyle = 'rgba(255,255,255,0.06)';
  ctx.lineWidth = 1;
  for (let x = cx % gridStep; x < canvas.width; x += gridStep) {
    ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, canvas.height); ctx.stroke();
  }
  for (let y = cy % gridStep; y < canvas.height; y += gridStep) {
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(canvas.width, y); ctx.stroke();
  }
  ctx.strokeStyle = 'rgba(255,216,102,0.35)';
  ctx.lineWidth = 1;
  ctx.beginPath(); ctx.moveTo(cx - 6, cy); ctx.lineTo(cx + 6, cy); ctx.stroke();
  ctx.beginPath(); ctx.moveTo(cx, cy - 6); ctx.lineTo(cx, cy + 6); ctx.stroke();

  const weaponSelect = document.getElementById('crosshair-weapon');
  const weaponToken = weaponSelect ? weaponSelect.value : '';
  const elements = crosshairParsedElements();
  const group = crosshairResolvedGroup(elements, weaponToken);
  drawCrosshairShapes(ctx, elements, group, cx, cy, zoom, hudSelectedKey);

  const resolvedLabel = document.getElementById('crosshair-resolved');
  if (resolvedLabel) {
    if (group) {
      resolvedLabel.textContent = 'resolved: ' + group;
    } else {
      const w = crosshairSelectors.weapons.find(x => x.token === weaponToken);
      resolvedLabel.textContent = 'no crosshair for ' + (w ? w.name : '(no body)');
    }
  }
}

// Click-to-select: the drawn row nearest the click (distance to segment for line, |dist -
// radius| for circle, inside the text box for text) within 6 reference px (scaled by zoom); else
// clears the selection. Reuses selectHudElement so the row highlights and scrolls like a click on
// the main preview.
function setupCrosshairPreviewClick() {
  const canvas = document.getElementById('crosshair-preview');
  if (!canvas || canvas.dataset.crosshairClickWired) return;
  canvas.dataset.crosshairClickWired = '1';
  canvas.addEventListener('click', (event) => {
    const bounds = canvas.getBoundingClientRect();
    const px = (event.clientX - bounds.left) * (canvas.width / bounds.width);
    const py = (event.clientY - bounds.top) * (canvas.height / bounds.height);
    const zoomSelect = document.getElementById('crosshair-zoom');
    const zoom = zoomSelect ? (Number(zoomSelect.value) || 4) : 4;
    const cx = canvas.width / 2, cy = canvas.height / 2;
    const weaponSelect = document.getElementById('crosshair-weapon');
    const weaponToken = weaponSelect ? weaponSelect.value : '';
    const elements = crosshairParsedElements();
    const group = crosshairResolvedGroup(elements, weaponToken);
    const pickRadius = 6 * zoom;
    let hitKey = null, bestDist = Infinity;
    for (const el of elements) {
      if (!el.enabled || el.group !== group) continue;
      const t = el.tokens;
      const offsetParts = (t.offset || '0,0').split(',').map(Number);
      const ox = cx + (offsetParts[0] || 0) * zoom;
      const oy = cy + (offsetParts[1] || 0) * zoom;
      let dist = Infinity;
      if (t.type === 'line') {
        const fromParts = (t.from || '0,0').split(',').map(Number);
        const toParts = (t.to || '0,0').split(',').map(Number);
        dist = distToSegment(px, py, ox + (fromParts[0] || 0) * zoom, oy + (fromParts[1] || 0) * zoom,
                             ox + (toParts[0] || 0) * zoom, oy + (toParts[1] || 0) * zoom);
      } else if (t.type === 'circle') {
        const r = (Number(t.radius) || 0) * zoom;
        dist = Math.abs(Math.hypot(px - ox, py - oy) - r);
      } else if (t.type === 'text') {
        const fontPx = (Number(t.font) || 16) * zoom;
        const measureCtx = canvas.getContext('2d');
        measureCtx.font = fontPx + 'px monospace';
        const textW = measureCtx.measureText(t.text || '').width;
        if (px >= ox && px <= ox + textW && py >= oy && py <= oy + fontPx) dist = 0;
      }
      if (dist <= pickRadius && dist < bestDist) { bestDist = dist; hitKey = el.key; }
    }
    selectHudElement(hitKey, true);
  });
}

// snake_case config token -> "Title Case" display text ("disc_launcher_s" -> "Disc Launcher S"),
// for the loadouts domain's weapon-slot choices only (their token IS the option's value; this only
// changes what the option reads as). Every other domain's enum choices (suit, game_mode, ...) show
// the raw token, same as before.
function titleCaseToken(token) {
  return token.split('_').map(w => w.charAt(0).toUpperCase() + w.slice(1)).join(' ');
}

function makeSelectRow(parent, field, key, value) {
  const row = document.createElement('div');
  row.className = 'row';
  markAdvanced(row, field);
  const label = document.createElement('label');
  label.textContent = key;
  row.append(label);
  const select = document.createElement('select');
  select.id = 'k_' + key;
  const labelize = t => t;
  for (const choice of field.choices) {
    const option = document.createElement('option');
    option.value = choice;
    option.textContent = labelize(choice);
    if (choice === value) option.selected = true;
    select.append(option);
  }
  select.onchange = () => { values[key] = select.value; };
  row.append(select);
  parent.append(row);
}

function makeBindRow(parent, key, value) {
  const row = document.createElement('div');
  row.className = 'row';
  markAdvanced(row, fieldsByKey[key]);
  const label = document.createElement('label');
  label.textContent = key.startsWith('bind_') ? key.slice('bind_'.length) : key;
  row.append(label);
  const parts = value.split(',').map(s => s.trim());
  const slots = [parts[0] || '', parts[1] || ''];
  const commit = () => {
    values[key] = slots[1] ? slots[0] + ', ' + slots[1] : slots[0];
  };
  for (let i = 0; i < 2; i++) {
    const field = document.createElement('input');
    field.className = 'bind';
    field.readOnly = true;
    field.value = slots[i];
    field.onfocus = () => {
      field.classList.add('capturing');
      const old = field.value;
      field.value = 'press key / mouse ...';
      const done = (name) => {
        field.value = name === null ? old : name;
        slots[i] = field.value;
        commit();
        field.classList.remove('capturing');
        window.removeEventListener('keydown', onKey, true);
        field.removeEventListener('mousedown', onMouse, true);
        field.removeEventListener('wheel', onWheel, true);
        field.blur();
      };
      const onKey = (e) => {
        e.preventDefault();
        e.stopPropagation();
        if (e.code === 'Escape') return done(null);
        if (e.code === 'Backspace') return done('');
        const name = sdlName(e);
        if (name !== null) done(name);
      };
      const onMouse = (e) => {
        e.preventDefault();
        e.stopPropagation();
        done(mouseNames[e.button] || null);
      };
      const onWheel = (e) => {
        e.preventDefault();
        e.stopPropagation();
        if (e.deltaY === 0) return;
        done(e.deltaY < 0 ? 'Mouse Wheel Up' : 'Mouse Wheel Down');
      };
      window.addEventListener('keydown', onKey, true);
      field.addEventListener('mousedown', onMouse, true);
      field.addEventListener('wheel', onWheel, true);
    };
    row.append(field);
  }
  parent.append(row);
}

async function load() {
  schema = await (await fetch('/schema')).json();
  fieldsByKey = {};
  for (const field of schema.fields) fieldsByKey[field.key] = field;

  const text = await (await fetch('/config')).text();
  values = {};
  keyOrder = [];
  for (const line of text.split('\n')) {
    const t = line.trim();
    if (t.length === 0 || t.startsWith('#')) continue;
    const eq = t.indexOf('=');
    if (eq < 0) continue;
    const key = t.slice(0, eq).trim();
    values[key] = t.slice(eq + 1).trim();
    keyOrder.push(key);
  }
  const forms = {
    player: document.getElementById('form-player'),
    settings: document.getElementById('form-settings'),
    serve: document.getElementById('form-serve'),
    bindings: document.getElementById('form-bindings'),
    loadouts: document.getElementById('form-loadouts'),
    hud: document.getElementById('form-hud'),
  };
  for (const tab in forms) forms[tab].innerHTML = '';
  for (const key of keyOrder) {
    const field = fieldsByKey[key];
    if (field && field.hidden) continue;
    const kind = field ? field.kind : 'string';
    const section = field ? field.section : 'graphics';
    // The loadouts tab renders its own two-column cards below (renderLoadoutsTab), reading the
    // same `values`/`fieldsByKey` this loop fills but laying them out itself.
    if (section === 'loadouts') continue;
    const parent = forms[field ? tabFor(section) : 'settings'];
    if (kind === 'keybind') makeBindRow(parent, key, values[key]);
    else if (kind === 'enum') makeSelectRow(parent, field, key, values[key]);
    else if (section === 'hud') makeHudRow(parent, field, key, values[key]);
    else makeRow(parent, field, key, values[key]);
  }
  hudResetUndoAndSelection();
  applyHudLayoutKind();
  renderHudPreview();
  setupHudPreviewDrag();

  const activeResponse = await fetch('/configs/active');
  const active = activeResponse.ok ? await activeResponse.json() : {};
  for (const domain in domainTab) {
    activeSelection[domain] = active[domain] || 'default';
    loadedText[domain] = serializeDomain(domain);
  }
  await loadConfigsList();
  for (const domain in domainTab) renderCfgBar(domain);

  await loadCrosshairSelectors();
  await loadCrosshairsList();
  await crosshairLoad('default');
  renderCrosshairCfgBar();
  setupCrosshairPreviewClick();

  await loadLoadoutTables();
  renderLoadoutsTab();
}

// GET /configs: domain -> discovered names (defaults union saves), so every
// selector offers exactly what's on disk.
async function loadConfigsList() {
  configsByDomain = await (await fetch('/configs')).json();
}

// The per-domain selector + "save as" control that sits atop each domain's
// tab: choosing a name loads that saved config's fields in place; typing a
// name and pressing "save as" writes the CURRENT field values under it.
function renderCfgBar(domain) {
  const bar = document.getElementById('cfg-' + domain);
  if (!bar) return;
  bar.innerHTML = '';
  const label = document.createElement('label');
  label.textContent = domain + ' config';
  bar.append(label);
  const select = document.createElement('select');
  const names = (configsByDomain[domain] || ['default']).slice();
  if (activeSelection[domain] && !names.includes(activeSelection[domain]))
    names.push(activeSelection[domain]);
  for (const name of names) {
    const option = document.createElement('option');
    option.value = name;
    option.textContent = name;
    if (name === activeSelection[domain]) option.selected = true;
    select.append(option);
  }
  select.onchange = () => loadDomainConfig(domain, select.value);
  bar.append(select);
  const nameInput = document.createElement('input');
  nameInput.placeholder = 'save as name';
  bar.append(nameInput);
  const saveAsButton = document.createElement('button');
  saveAsButton.className = 'small';
  saveAsButton.textContent = 'save as';
  saveAsButton.onclick = () => saveDomainConfigAs(domain, nameInput.value.trim());
  bar.append(saveAsButton);
}

// Fields belonging to one domain, in schema order.
function fieldsForDomain(domain) {
  return schema.fields.filter(f => f.section === domain);
}

// "loadout_<i>_..." -> "Loadout <i>", null for any other key -- the loadouts domain's per-row
// grouping (CSS/DOM only, the schema itself stays 54 flat rows).
function appendGroupHeading(parent, label) {
  const heading = document.createElement('div');
  heading.className = 'group-heading';
  heading.textContent = label;
  parent.append(heading);
}

// Re-renders just one domain's field form (every domain maps to exactly one
// tab's form today) from `values`, after a domain-scoped load/save.
function renderDomainForm(domain) {
  if (domain === 'loadouts') {
    renderLoadoutsTab();
    return;
  }
  const formId = { graphics: 'form-settings', input: 'form-bindings', player: 'form-player',
                    server: 'form-serve', hud: 'form-hud' }[domain];
  if (!formId) return;
  const parent = document.getElementById(formId);
  parent.innerHTML = '';
  for (const field of fieldsForDomain(domain)) {
    if (field.hidden) continue;
    if (field.kind === 'keybind') makeBindRow(parent, field.key, values[field.key] || '');
    else if (field.kind === 'enum') makeSelectRow(parent, field, field.key, values[field.key] || '');
    else if (domain === 'hud') makeHudRow(parent, field, field.key, values[field.key] || '');
    else makeRow(parent, field, field.key, values[field.key] || '');
  }
  if (domain === 'hud') {
    hudResetUndoAndSelection();
    applyHudLayoutKind();
    renderHudPreview();
    setupHudPreviewDrag();
  }
  if (domain === 'player') {
    const tutorialField = document.getElementById('k_tutorial_completed');
    if (tutorialField) tutorialField.addEventListener('input', refreshPlayButtons);
    refreshPlayButtons();
  }
}

// -- loadouts tab: nine two-column cards, pickers left (the same
// `loadout_N_...` schema fields/`values` every other tab uses, so save/load/`values[]` are
// untouched), stats right, computed from `/loadout_tables` -- the same tables the in-game screen
// reads through unbound/game/loadout_stats.hpp, so the two never show different numbers.
let loadoutTables = { suits: [], weapons: [], melee_weapons: [], arm_items: [], chassis: [],
                      payloads: [], grenade_blasts: [], default_deployable: '', warning: '' };
// Card index (1..9) -> the weapon-slot number (1..4) last edited on that card, for the right
// column's own weapon block -- mirrors the in-game screen's `LoadoutScreen::focused_slot`.
let loadoutFocusSlot = {};

async function loadLoadoutTables() {
  loadoutTables = await (await fetch('/loadout_tables')).json();
}

function loadoutSuitInfo(token) {
  return loadoutTables.suits.find(s => s.token === token) || loadoutTables.suits[0];
}

function loadoutWeaponInfo(token) {
  return loadoutTables.weapons.find(w => w.token === token);
}

// The melee slot's own table (blade/shock lance), a separate list from
// loadoutTables.weapons (the four numbered positions' own list, which excludes every melee-
// category token).
function loadoutMeleeInfo(token) {
  return loadoutTables.melee_weapons.find(m => m.token === token) || loadoutTables.melee_weapons[0];
}

function loadoutArmItemInfo(token) {
  return loadoutTables.arm_items.find(a => a.token === token);
}

// Mirrors unbound/game/loadout.hpp's capacityHolds: for each class c from large down to sidearm,
// the
// count of `tokens` (weapon config tokens over the four numbered positions; "none" ignored)
// whose own category ranks >= c must stay within `suitToken`'s own capacity summed over classes
// >= c.
function loadoutCapacityHolds(suitToken, tokens) {
  const rank = { sidearm: 0, small: 1, medium: 2, large: 3 };
  const used = [0, 0, 0, 0];
  for (const token of tokens) {
    if (token === 'none') continue;
    const weapon = loadoutWeaponInfo(token);
    if (!weapon || !(weapon.category in rank)) continue;
    used[rank[weapon.category]]++;
  }
  const suit = loadoutSuitInfo(suitToken);
  const capacity = [suit.capacity.sidearm, suit.capacity.small, suit.capacity.medium,
                    suit.capacity.large];
  let usedSum = 0, capacitySum = 0;
  for (let c = 3; c >= 0; c--) {
    usedSum += used[c];
    capacitySum += capacity[c];
    if (usedSum > capacitySum) return false;
  }
  return true;
}

// The combo options for numbered position `slotIndex` (0-based over `currentTokens`): "none"
// plus every non-`arm_only` weapon `loadoutCapacityHolds` still accepts once it replaces that
// position -- the live-filtered option list `weaponOptionsForSlot`/`weaponFitsLoadout`
// (unbound/game/loadout.hpp) give the in-game screen.
function loadoutWeaponOptionsForPosition(suitToken, currentTokens, slotIndex) {
  const options = ['none'];
  for (const weapon of loadoutTables.weapons) {
    if (weapon.arm_only) continue;
    const trial = currentTokens.slice();
    trial[slotIndex] = weapon.token;
    if (loadoutCapacityHolds(suitToken, trial)) options.push(weapon.token);
  }
  return options;
}

// The arm slot's own weapon options (only shown while arm_item is "weapon"): "none" plus every
// sidearm/small-category weapon (the arm's own fixed capacity, unaffected by
// loadoutCapacityHolds -- unbound/game/loadout.hpp's weaponFitsLoadout never runs the numbered-
// position capacity rule for `InventorySlot::k_arm`).
function loadoutArmWeaponOptions() {
  const options = ['none'];
  for (const weapon of loadoutTables.weapons) {
    if (weapon.category === 'sidearm' || weapon.category === 'small') options.push(weapon.token);
  }
  return options;
}

// The capacity pip rows -- mirrors unbound/game/loadout_stats.hpp's `capacityPipRows`: one row per
// unit of the suit's capacity in sidearm/small/medium/large order; the carried weapons (positions
// 1-4, not "none", not melee), class descending and ties by position ascending, each take the
// smallest-class free row whose class is at least their own; a weapon left without a row is absent.
// `tokens[i]` is position i + 1's weapon token.
// ISSUE 26-09-07-13 Browser loadout panel: live refresh, tables, sanitising, cards
function loadoutCapacityPipRows(suit, tokens) {
  const categories = ['sidearm', 'small', 'medium', 'large'];
  const pipCount = { sidearm: 1, small: 2, medium: 3, large: 4 };
  const rows = [];
  for (const category of categories) {
    for (let n = 0; n < suit.capacity[category]; n++) {
      rows.push({ category, pips: pipCount[category], filled: 0, position: null });
    }
  }
  const carried = [];
  tokens.forEach((token, index) => {
    if (token === 'none') return;
    const weapon = loadoutWeaponInfo(token);
    if (weapon && weapon.category in pipCount) {
      carried.push({ position: index + 1, category: weapon.category });
    }
  });
  carried.sort((a, b) => pipCount[b.category] - pipCount[a.category] || a.position - b.position);
  for (const weapon of carried) {
    const row = rows.find(r => r.position === null &&
                               pipCount[r.category] >= pipCount[weapon.category]);
    if (!row) continue;
    row.position = weapon.position;
    row.filled = pipCount[weapon.category];
  }
  return rows.map(row => ({ label: (row.position === null ? '-' : String(row.position)) + ' ' +
                                   row.category,
                            pips: row.pips, filled: row.filled }));
}

// The grenade chassis/payload description lines and the matching blast line -- mirrors
// app/loadout_panel_model.hpp's `LoadoutPanelModel::grenade_lines` while the arm is the grenade
// arm, else none.
// ISSUE 26-09-20-08 Loadout stat text, labels, rounding and blade card lines
function loadoutGrenadeLines(armItemToken, chassisToken, payloadToken) {
  if (armItemToken !== 'grenade') return [];
  const chassis = loadoutTables.chassis.find(c => c.token === chassisToken);
  const payload = loadoutTables.payloads.find(p => p.token === payloadToken);
  const blast = loadoutTables.grenade_blasts.find(
      b => b.chassis === chassisToken && b.payload === payloadToken);
  return [chassis ? chassis.description : '', payload ? payload.description : '',
          blast ? blast.line : ''];
}

// The arm's own line -- mirrors unbound/game/loadout_stats.hpp's `LoadoutStats::arm_line` rule
// verbatim (`suit.grenades` is that suit's own `armCapacity` for every item but the placed
// turrets, whose count is their arm item's own "capacity" for the suit): always "Arm: " followed
// by one of the items' own shape, per that field's own doc.
function loadoutArmLine(armItemToken, suit, armWeaponToken, chassisToken, payloadToken) {
  if (armItemToken === 'protector' || armItemToken === 'marker') {
    const info = loadoutArmItemInfo(armItemToken);
    const count = info ? info.capacity[suit.token] : 0;
    return 'Arm: ' + count + ' x ' +
           (armItemToken === 'protector' ? 'Protector turret' : 'Marker turret');
  }
  if (armItemToken === 'weapon') {
    if (armWeaponToken === 'railgun') return 'Arm: ' + suit.grenades + ' shots · Railgun';
    const weapon = armWeaponToken !== 'none' ? loadoutWeaponInfo(armWeaponToken) : null;
    return 'Arm: ' + (weapon ? weapon.name : 'none');
  }
  if (armItemToken === 'grapple') return 'Arm: ' + suit.grenades + ' x Grapple';
  return 'Arm: ' + suit.grenades + ' x ' + titleCaseToken(chassisToken) + ' ' +
         titleCaseToken(payloadToken);
}

// One "key = value" row reused by every card field: a plain text/select input built directly
// (not makeRow/makeSelectRow, which label themselves with the raw schema key) so the card reads
// "name"/"suit"/"slot 1"/... instead of "loadout_3_name"/"loadout_3_suit"/"loadout_3_weapon_1".
function loadoutTextRow(parent, label, key) {
  const row = document.createElement('div');
  row.className = 'row';
  const labelEl = document.createElement('label');
  labelEl.textContent = label;
  row.append(labelEl);
  const input = document.createElement('input');
  input.type = 'text';
  input.id = 'k_' + key;
  input.value = values[key] || '';
  input.oninput = () => { values[key] = input.value; };
  row.append(input);
  parent.append(row);
}

// `store` is the object the row reads and writes (the config `values` unless given; the model
// tab passes its own), `idPrefix` the select's id prefix. Returns the row.
function loadoutSelectRow(parent, label, key, options, onChange, store = values, idPrefix = 'k_') {
  const row = document.createElement('div');
  row.className = 'row';
  const labelEl = document.createElement('label');
  labelEl.textContent = label;
  row.append(labelEl);
  const select = document.createElement('select');
  select.id = idPrefix + key;
  const current = store[key] || options[0].value;
  for (const option of options) {
    const optionEl = document.createElement('option');
    optionEl.value = option.value;
    optionEl.textContent = option.label;
    if (option.value === current) optionEl.selected = true;
    select.append(optionEl);
  }
  select.onchange = () => { store[key] = select.value; onChange(); };
  row.append(select);
  parent.append(row);
  return row;
}

// A select that does not map one-to-one onto a config key (the arm category, the chassis with its
// Deployable entry): shows `current`, an option carrying `disabled: true` cannot be picked, and a
// pick calls `onPick(value)`, which writes whatever keys it implies.
function loadoutChoiceRow(parent, label, id, options, current, onPick) {
  const row = document.createElement('div');
  row.className = 'row';
  const labelEl = document.createElement('label');
  labelEl.textContent = label;
  row.append(labelEl);
  const select = document.createElement('select');
  select.id = id;
  for (const option of options) {
    const optionEl = document.createElement('option');
    optionEl.value = option.value;
    optionEl.textContent = option.label;
    if (option.disabled) optionEl.disabled = true;
    if (option.value === current) optionEl.selected = true;
    select.append(optionEl);
  }
  select.onchange = () => onPick(select.value);
  row.append(select);
  parent.append(row);
}

function loadoutIsDeployable(token) {
  const info = loadoutArmItemInfo(token);
  return !!(info && info.deployable);
}

function loadoutDeployableSelectable(suitToken, token) {
  const info = loadoutArmItemInfo(token);
  return !!(info && info.capacity[suitToken] >= 1);
}

function loadoutWeaponSelectOptions(tokens) {
  return tokens.map(token => ({ value: token, label: token === 'none' ? 'none'
                                                                       : titleCaseToken(token) }));
}

// Appends one bordered `.loadout-block` (mirroring the in-game screen's own ImGui::Separator()
// between blocks) holding one `<div>` per line -- skipped entirely for an empty block (the
// weapon block while nothing is focused).
function appendLoadoutBlock(right, lines) {
  if (lines.length === 0) return;
  const block = document.createElement('div');
  block.className = 'loadout-block';
  for (const line of lines) {
    const div = document.createElement('div');
    div.textContent = line;
    block.append(div);
  }
  right.append(block);
}

function renderLoadoutRightColumn(right, suit, currentTokens, armItemToken, armWeaponToken,
                                  chassisToken, payloadToken, focusSlot, meleeToken) {
  right.innerHTML = '';

  const suitLines = [
    suit.name,
    'Hitpoints ' + suit.hitpoints,
    'Shield ' + suit.shield,
    'Energy ' + suit.energy + ' (+' + suit.regen + '/s)',
    'Mass ' + Math.round(suit.mass_kg) + ' kg',
    'Thrusters ' + suit.thrusters,
    'Weapon slots ' + suit.slots,
  ];

  const capacityLines = loadoutCapacityPipRows(suit, currentTokens).map(
      row => row.label + ' ' + '\u25CF'.repeat(row.filled) +
             '\u25CB'.repeat(row.pips - row.filled));

  // focusSlot === 'melee' shows the melee slot's own stat lines --
  // mirrors game/loadout_stats.hpp's meleeStatLines (name, "per hit <n> (armor)", "knockback <n>
  // N·s", then for a shock weapon "Energy cost <n>", "Hit: <pct> % of target energy, overcharge
  // <s> s").
  const weaponLines = [];
  if (focusSlot === 'melee') {
    const melee = loadoutMeleeInfo(meleeToken);
    if (melee) {
      weaponLines.push(melee.name);
      weaponLines.push('per hit ' + melee.armor_damage + ' (armor)');
      weaponLines.push('knockback ' + Math.round(melee.knockback_ns) + ' N·s');
    }
    if (melee && melee.shock) {
      weaponLines.push('Energy cost ' + melee.energy_cost);
      weaponLines.push('Hit: ' + melee.shock_damage_percent + ' % of target energy, overcharge ' +
                       melee.overcharge_s + ' s');
    }
  } else if (focusSlot && focusSlot <= suit.slots) {
    const token = currentTokens[focusSlot - 1];
    const weapon = token !== 'none' ? loadoutWeaponInfo(token) : null;
    if (weapon) {
      weaponLines.push(weapon.name);
      weaponLines.push('dps ' + Math.round(weapon.dps));
      weaponLines.push('per hit ' + Math.round(weapon.shot_damage));
      weaponLines.push('knockback ' + Math.round(weapon.knockback_ns) + ' N·s');
      // Two decimals, not one -- a slow-firing weapon's own rate (e.g. the mortar's 0.4762/s)
      // would otherwise round coarsely enough that rate * per-hit visibly disagrees with dps.
      weaponLines.push('rate ' + weapon.rate.toFixed(2) + '/s');
      weaponLines.push('speed ' + Math.round(weapon.speed_kph) + ' km/h');
      if (weapon.splash_m > 0) weaponLines.push('splash ' + weapon.splash_m.toFixed(1) + ' m');
      if (weapon.magazine > 0) {
        weaponLines.push('magazine ' + weapon.magazine + ', reload ' +
                         weapon.reload_s.toFixed(1) + ' s');
      }
    }
  }

  const armLines = [loadoutArmLine(armItemToken, suit, armWeaponToken, chassisToken, payloadToken)];

  appendLoadoutBlock(right, suitLines);
  appendLoadoutBlock(right, capacityLines);
  appendLoadoutBlock(right, weaponLines);
  appendLoadoutBlock(right, armLines.concat(
      loadoutGrenadeLines(armItemToken, chassisToken, payloadToken)));

  const armInfo = loadoutArmItemInfo(armItemToken);
  if (armInfo && !armInfo.flag_capable) {
    const warning = document.createElement('div');
    warning.className = 'warning';
    warning.textContent = loadoutTables.warning;
    right.append(warning);
  }
}

function renderLoadoutCard(i) {
  const nameKey = 'loadout_' + i + '_name';
  const suitKey = 'loadout_' + i + '_suit';
  const meleeKey = 'loadout_' + i + '_melee';
  const armItemKey = 'loadout_' + i + '_arm_item';
  const armWeaponKey = 'loadout_' + i + '_arm_weapon';
  const chassisKey = 'loadout_' + i + '_grenade_chassis';
  const payloadKey = 'loadout_' + i + '_grenade_payload';
  const slotKeys = [1, 2, 3, 4].map(n => 'loadout_' + i + '_weapon_' + n);

  const suitToken = values[suitKey] || 'light';
  const suit = loadoutSuitInfo(suitToken);
  const armItemToken = values[armItemKey] || 'grenade';
  const currentTokens = slotKeys.map(key => values[key] || 'none');

  const card = document.createElement('div');
  card.className = 'loadout-card';
  appendGroupHeading(card, 'Loadout ' + i);

  const columns = document.createElement('div');
  columns.className = 'loadout-columns';
  const left = document.createElement('div');
  left.className = 'loadout-left';
  const right = document.createElement('div');
  right.className = 'loadout-right';
  columns.append(left, right);
  card.append(columns);

  loadoutTextRow(left, 'name', nameKey);
  loadoutSelectRow(left, 'suit', suitKey,
                   loadoutTables.suits.map(s => ({ value: s.token, label: s.name })),
                   () => {
                     const held = values[armItemKey] || 'grenade';
                     if (loadoutIsDeployable(held) &&
                         !loadoutDeployableSelectable(values[suitKey] || 'light', held)) {
                       values[armItemKey] = loadoutTables.default_deployable;
                     }
                     renderLoadoutsTab();
                   });

  // The melee slot's own combo, ahead of the numbered positions (it is
  // always present, on every suit) -- no 'none' option, the melee slot may never sit empty.
  loadoutSelectRow(left, 'melee', meleeKey,
                   loadoutTables.melee_weapons.map(m => ({ value: m.token, label: m.name })),
                   () => { loadoutFocusSlot[i] = 'melee'; renderLoadoutsTab(); });

  for (let s = 0; s < suit.slots; s++) {
    const key = slotKeys[s];
    const options = loadoutWeaponSelectOptions(
        loadoutWeaponOptionsForPosition(suitToken, currentTokens, s));
    loadoutSelectRow(left, 'slot ' + (s + 1), key, options, () => {
      loadoutFocusSlot[i] = s + 1;
      renderLoadoutsTab();
    });
  }

  const deployableHeld = loadoutIsDeployable(armItemToken);
  const armCategory = armItemToken === 'weapon' || armItemToken === 'grapple' ? armItemToken
                                                                              : 'utility';
  loadoutChoiceRow(left, 'arm', 'k_' + armItemKey,
                   [{ value: 'utility', label: 'Utility' }, { value: 'weapon', label: 'Weapon' },
                    { value: 'grapple', label: 'Grapple' }],
                   armCategory, value => {
                     if (value === 'utility') {
                       if (armCategory !== 'utility') values[armItemKey] = 'grenade';
                     } else {
                       values[armItemKey] = value;
                     }
                     renderLoadoutsTab();
                   });

  if (armCategory === 'weapon') {
    loadoutSelectRow(left, 'arm weapon', armWeaponKey,
                     loadoutWeaponSelectOptions(loadoutArmWeaponOptions()), renderLoadoutsTab);
  }
  if (armCategory === 'utility') {
    const chassisOptions =
        loadoutTables.chassis.map(c => ({ value: c.token, label: titleCaseToken(c.token) }));
    chassisOptions.push({ value: 'deployable', label: 'Deployable' });
    const shownChassis = deployableHeld ? 'deployable'
                                        : (values[chassisKey] || chassisOptions[0].value);
    loadoutChoiceRow(left, 'chassis', 'k_' + chassisKey, chassisOptions, shownChassis, value => {
      if (value === 'deployable') {
        if (!deployableHeld) values[armItemKey] = loadoutTables.default_deployable;
      } else {
        values[armItemKey] = 'grenade';
        values[chassisKey] = value;
      }
      renderLoadoutsTab();
    });
    if (deployableHeld) {
      const deployableOptions = loadoutTables.arm_items.filter(a => a.deployable).map(a => ({
        value: a.token,
        label: a.deployable_label[suitToken],
        disabled: !(a.capacity[suitToken] >= 1),
      }));
      loadoutChoiceRow(left, 'deployable', 'k_loadout_' + i + '_deployable', deployableOptions,
                       armItemToken, value => {
                         values[armItemKey] = value;
                         renderLoadoutsTab();
                       });
    } else {
      loadoutSelectRow(left, 'payload', payloadKey,
                       loadoutTables.payloads.map(p => ({ value: p.token, label: titleCaseToken(p.token) })),
                       renderLoadoutsTab);
    }
  }

  renderLoadoutRightColumn(right, suit, currentTokens, armItemToken, values[armWeaponKey] || 'none',
                           values[chassisKey] || 'bouncy', values[payloadKey] || 'explosive',
                           loadoutFocusSlot[i], values[meleeKey] || 'melee');
  return card;
}

// Rebuilds the whole loadouts tab from `values`/`loadoutTables` -- called once at startup and
// again on every card edit (a full rebuild is simplest and, at nine small cards, cheap; it also
// keeps every card's hidden/shown pickers and its own right column consistent with `values` in
// one place).
function renderLoadoutsTab() {
  const parent = document.getElementById('form-loadouts');
  if (!parent || loadoutTables.suits.length === 0) return;
  parent.innerHTML = '';
  for (let i = 1; i <= 9; i++) parent.append(renderLoadoutCard(i));
}

// The three ordinary Play buttons grey out until the player's own
// tutorial_completed field reads 1: the core tutorials are
// "kind-of obligatory". Re-run after the player form renders
// and on every edit of that one field. Connect also greys while the last
// query of the current address answered "full:" (serverFullLock).
let serverFullLock = false;
function refreshPlayButtons() {
  const field = document.getElementById('k_tutorial_completed');
  const locked = !field || field.value !== '1';
  for (const id of ['btn-play-local', 'btn-play-host', 'btn-play-connect']) {
    const button = document.getElementById(id);
    if (button) button.disabled = locked || (id === 'btn-play-connect' && serverFullLock);
  }
  const note = document.getElementById('play-locked-note');
  if (note) note.style.display = locked ? '' : 'none';
  const fullNote = document.getElementById('play-full-note');
  if (fullNote) fullNote.style.display = serverFullLock ? '' : 'none';
}

async function loadDomainConfig(domain, name) {
  const r = await fetch('/configs/' + domain + '/' + name);
  if (!r.ok) {
    document.getElementById('status').textContent = 'load failed: ' + await r.text();
    return;
  }
  const text = await r.text();
  for (const line of text.split('\n')) {
    const t = line.trim();
    if (t.length === 0 || t.startsWith('#')) continue;
    const eq = t.indexOf('=');
    if (eq < 0) continue;
    const key = t.slice(0, eq).trim();
    values[key] = t.slice(eq + 1).trim();
    if (!keyOrder.includes(key)) keyOrder.push(key);
  }
  activeSelection[domain] = name;
  loadedText[domain] = serializeDomain(domain);
  renderDomainForm(domain);
  renderCfgBar(domain);
}

// Serializes just one domain's current field values as `key = value` text
// (the body /configs/<domain>/<name> expects).
function serializeDomain(domain) {
  return fieldsForDomain(domain).map(f => f.key + ' = ' + (values[f.key] || '')).join('\n') + '\n';
}

// The default config is read-only: asks for a new name for `domains`' changes. Returns the
// trimmed name, or null (status "not saved") on cancel or an empty answer.
function promptReadOnlyName(domains) {
  const answer = prompt('The default config is read-only. Save your changes to ' +
                        domains.join(', ') + ' as:');
  const name = answer === null ? '' : answer.trim();
  if (!name) {
    document.getElementById('status').textContent = 'not saved';
    return null;
  }
  return name;
}
// POSTs each of `domains` under `name` and makes it their active selection. False (the response
// text shown as the status) on the first non-2xx answer.
async function saveDomainsUnder(domains, name) {
  for (const domain of domains) {
    const r = await fetch('/configs/' + domain + '/' + name,
                          { method: 'POST', body: serializeDomain(domain) });
    document.getElementById('status').textContent = await r.text();
    if (!r.ok) return false;
    activeSelection[domain] = name;
    loadedText[domain] = serializeDomain(domain);
  }
  return true;
}
async function saveDomainConfigAs(domain, name) {
  if (!name || name === 'default') {
    name = promptReadOnlyName([domain]);
    if (name === null) return;
  }
  if (!(await saveDomainsUnder([domain], name))) return;
  await fetch('/configs/active', { method: 'POST', body: activeSelectionText() });
  await loadConfigsList();
  renderCfgBar(domain);
}

function serialize() {
  return keyOrder.map(k => k + ' = ' + (values[k] || '')).join('\n') + '\n';
}
// The active-selection file (domain = name per line): which saved config each
// domain launches with. Persisted before every start so a spawned child
// (which reads active.cfg fresh off disk) inherits exactly what's selected
// here -- the same "shared working directory" trick /config already relies
// on.
function activeSelectionText() {
  let out = '';
  for (const domain in domainTab) out += domain + ' = ' + activeSelection[domain] + '\n';
  return out;
}
// Save: domains changed on top of the read-only default are first saved under a prompted name
// (and made active), then active.cfg is written BEFORE the merged /config, so the server resolves
// the new names and never writes a default file. Resolves true only when everything was saved.
async function save() {
  const protectedChanged = [];
  for (const domain in domainTab) {
    if (activeSelection[domain] === 'default' && serializeDomain(domain) !== loadedText[domain])
      protectedChanged.push(domain);
  }
  if (protectedChanged.length > 0) {
    const name = promptReadOnlyName(protectedChanged);
    if (name === null) return false;
    if (!(await saveDomainsUnder(protectedChanged, name))) return false;
  }
  await fetch('/configs/active', { method: 'POST', body: activeSelectionText() });
  const r = await fetch('/config', { method: 'POST', body: serialize() });
  document.getElementById('status').textContent = await r.text();
  if (r.ok) {
    for (const domain in domainTab) loadedText[domain] = serializeDomain(domain);
  }
  await loadConfigsList();
  for (const domain in domainTab) renderCfgBar(domain);
  return r.ok;
}
async function queryServer() {
  const address = document.getElementById('play-address').value.trim();
  const info = document.getElementById('play-info');
  if (address.length === 0) { info.textContent = 'enter an address first.'; return; }
  info.textContent = 'querying ' + address + ' ...';
  const r = await fetch('/query', { method: 'POST', body: address });
  const text = await r.text();
  info.textContent = text;
  serverFullLock = text.startsWith('full:');
  refreshPlayButtons();
}
// Low-tick-rate "watch" canvas: a minimap of a running server, polled out-of-band from this
// panel process -- the browser-side form of the HUD minimap (overview/overview.hpp), same terrain
// grid, same agent/shot/blast shapes, drawn from JSON instead of ImGui.
// unbound/common/weapon/projectile_palette.hpp's projectileHue, indexed by the raw weapon::ProjectileType byte
// (unbound/common/weapon/projectile_type.hpp) --
// the browser's own SDL-free read of the same palette the HUD minimap draws its shot dots and
// blast rings in. Filled in server-side (overviewProjectileRgbJs) so this is never a second,
// hand-duplicated table.
const overviewProjectileRgb = [/*__OVERVIEW_PROJECTILE_RGB__*/];
function overviewProjectileColor(kind, alpha) {
  const rgb = overviewProjectileRgb[kind] || overviewProjectileRgb[0];
  return 'rgba(' + rgb[0] + ',' + rgb[1] + ',' + rgb[2] + ',' + alpha + ')';
}
let watchTimer = null;
let watchTerrain = null;
let watchFailures = 0;
function toggleWatch() {
  const on = document.getElementById('play-watch').checked;
  const canvas = document.getElementById('play-map');
  if (on) {
    canvas.style.display = 'block';
    watchTerrain = null;
    watchFailures = 0;
    // pollOverview() runs its empty-address check synchronously (before its first await) and, on
    // an empty address, unchecks the box and recurses into toggleWatch() right here -- so the box
    // may already be unchecked again by the time this call returns. Re-read it rather than
    // unconditionally arming the interval, or that recursive call's "off" branch clears an
    // interval that does not exist yet and this line arms a dangling one anyway.
    pollOverview();
    if (document.getElementById('play-watch').checked) {
      watchTimer = setInterval(pollOverview, 500);
    }
  } else {
    if (watchTimer !== null) clearInterval(watchTimer);
    watchTimer = null;
    canvas.style.display = 'none';
  }
}
function drawWatchFrame(overview, canvas = document.getElementById('play-map'),
                        terrain = watchTerrain) {
  const ctx = canvas.getContext('2d');
  ctx.clearRect(0, 0, canvas.width, canvas.height);
  if (terrain === null) return;
  const scale = Math.min(canvas.width / terrain.map_w_mm, canvas.height / terrain.map_d_mm);
  const ox = canvas.width / 2;
  const oy = canvas.height / 2;
  // World +y is screen UP (north-up), the same flipped convention render/minimap_layout.hpp's
  // overviewToScreen uses -- screen y itself still grows downward, so subtract.
  const toScreen = (x_mm, y_mm) => [ox + x_mm * scale, oy - y_mm * scale];
  const cols = terrain.cols, rows = terrain.rows;
  const cellW = terrain.map_w_mm / cols, cellH = terrain.map_d_mm / rows;
  for (let row = 0; row < rows; row++) {
    for (let col = 0; col < cols; col++) {
      const shade = parseInt(terrain.shade_hex.substr((row * cols + col) * 2, 2), 16);
      const v = 40 + 180 * shade / 255;
      ctx.fillStyle = 'rgb(' + v + ',' + v + ',' + Math.round(v * 0.9) + ')';
      const [sx, sy] = toScreen(-terrain.map_w_mm / 2 + col * cellW,
                                -terrain.map_d_mm / 2 + row * cellH);
      ctx.fillRect(sx, sy, cellW * scale, cellH * scale);
    }
  }
  ctx.strokeStyle = '#dcdcdc';
  const [bx0, by0] = toScreen(-terrain.map_w_mm / 2, -terrain.map_d_mm / 2);
  ctx.strokeRect(bx0, by0, terrain.map_w_mm * scale, terrain.map_d_mm * scale);
  if (overview === null) return;
  for (const b of overview.blasts) {
    const alpha = 1 - b.age_ns / 350e6;
    if (alpha < 0) continue;
    ctx.strokeStyle = overviewProjectileColor(b.kind, alpha);
    const [sx, sy] = toScreen(b.x, b.y);
    ctx.beginPath();
    ctx.arc(sx, sy, Math.max(b.r * scale, 3), 0, 2 * Math.PI);
    ctx.stroke();
  }
  for (const s of overview.shots) {
    ctx.fillStyle = overviewProjectileColor(s.kind, 1);
    const [sx, sy] = toScreen(s.x, s.y);
    ctx.beginPath();
    ctx.arc(sx, sy, 1.5, 0, 2 * Math.PI);
    ctx.fill();
  }
  // ISSUE 26-09-20-22 config_server hardcoded suit/loadout lists
  const suitRadii = [3, 4, 5];
  for (const a of overview.agents) {
    const [sx, sy] = toScreen(a.x, a.y);
    ctx.fillStyle = a.color;
    ctx.beginPath();
    ctx.arc(sx, sy, suitRadii[a.suit] || 4, 0, 2 * Math.PI);
    ctx.fill();
    ctx.strokeStyle = 'black';
    ctx.lineWidth = 1;
    ctx.stroke();
  }
  const pennantHeight = 12;
  const drawPennant = (baseX_mm, baseY_mm, color, filled) => {
    const [bx, by] = toScreen(baseX_mm, baseY_mm);
    const topX = bx, topY = by - pennantHeight;
    const tipX = topX + 0.75 * pennantHeight, tipY = topY + 0.25 * pennantHeight;
    const attachX = topX, attachY = topY + 0.5 * pennantHeight;
    ctx.beginPath();
    ctx.moveTo(bx, by);
    ctx.lineTo(topX, topY);
    ctx.strokeStyle = filled ? '#ffffff' : color;
    ctx.lineWidth = 1.5;
    ctx.stroke();
    ctx.beginPath();
    ctx.moveTo(topX, topY);
    ctx.lineTo(tipX, tipY);
    ctx.lineTo(attachX, attachY);
    ctx.closePath();
    if (filled) {
      ctx.fillStyle = color;
      ctx.fill();
      ctx.strokeStyle = '#ffffff';
      ctx.lineWidth = 1;
      ctx.stroke();
    } else {
      ctx.strokeStyle = color;
      ctx.lineWidth = 1;
      ctx.stroke();
    }
  };
  for (const f of overview.flags) {
    drawPennant(f.sx, f.sy, f.color, false);
  }
  for (const f of overview.flags) {
    drawPennant(f.x, f.y, f.color, true);
  }
}
async function pollOverview() {
  const address = document.getElementById('play-address').value.trim();
  const info = document.getElementById('play-info');
  if (address.length === 0) {
    info.textContent = 'enter an address first.';
    document.getElementById('play-watch').checked = false;
    toggleWatch();
    return;
  }
  if (watchTerrain === null) {
    const tr = await (await fetch('/overview_terrain', { method: 'POST', body: address })).json();
    if (tr.ok) watchTerrain = tr;
  }
  const r = await (await fetch('/overview', { method: 'POST', body: address })).json();
  if (!r.ok) {
    watchFailures++;
    info.textContent = r.error;
    if (watchFailures >= 3) {
      document.getElementById('play-watch').checked = false;
      toggleWatch();
    }
    return;
  }
  watchFailures = 0;
  drawWatchFrame(r);
}
async function start(mode) {
  // The panel stays alive: every action launches an independent game/server
  // process, so one browser window can start a server and join it N times.
  if (!(await save())) return;
  const r = await fetch('/start', { method: 'POST', body: mode });
  document.getElementById('status').textContent = await r.text();
}
async function startConnect() {
  const address = document.getElementById('play-address').value.trim();
  if (address.length === 0) {
    document.getElementById('play-info').textContent = 'enter an address first.';
    return;
  }
  await start('connect ' + address);
}
// The replays tab: the recorded files of the replays directory, a Watch
// button per file, and a minimap preview drawn by drawWatchFrame from /replay_overview. At most
// one preview request is in flight; a slider move during it is requested when it returns.
let replayFile = null;
let replayTerrain = null;
let replayInFlight = false;
let replayPending = false;
let replayTimer = null;
// The play button's advance per tick and its tick period, in ms: 1x playback at 10 requests/s.
// The slider itself steps by 1 ms, so every duration's last frame is reachable.
const replayStepMs = 100;
function formatReplayMs(ms) {
  const s = Math.floor(ms / 1000);
  return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');
}
function formatReplayBytes(bytes) {
  if (bytes >= 1024 * 1024) return (bytes / (1024 * 1024)).toFixed(1) + ' MB';
  if (bytes >= 1024) return (bytes / 1024).toFixed(1) + ' kB';
  return bytes + ' B';
}
function replayCell(row, text) {
  const td = document.createElement('td');
  td.textContent = text;
  td.style.padding = '0.2em 0.5em';
  row.appendChild(td);
  return td;
}
async function loadReplays() {
  const r = await (await fetch('/replays')).json();
  document.getElementById('replays-dir').textContent = r.dir;
  const table = document.getElementById('replays-table');
  table.innerHTML = '';
  if (r.replays.length === 0) {
    document.getElementById('replays-info').textContent = 'no replays in ' + r.dir;
    return;
  }
  const head = document.createElement('tr');
  for (const title of ['map', 'role', 'fidelity', 'date', 'duration', 'size', '']) {
    replayCell(head, title).style.color = '#8fd6a0';
  }
  table.appendChild(head);
  for (const rep of r.replays) {
    const row = document.createElement('tr');
    row.style.cursor = 'pointer';
    if (!rep.ok) {
      const td = replayCell(row, rep.file + ' -- broken: ' + rep.error);
      td.colSpan = 7;
      td.style.color = '#ff4d4d';
      table.appendChild(row);
      continue;
    }
    row.title = rep.file;
    replayCell(row, rep.map);
    replayCell(row, rep.role);
    replayCell(row, rep.fidelity);
    replayCell(row, new Date(rep.started_unix_s * 1000).toLocaleString());
    replayCell(row, formatReplayMs(rep.duration_s * 1000) + (rep.truncated ? ' (cut)' : ''));
    replayCell(row, formatReplayBytes(rep.bytes));
    const watch = document.createElement('button');
    watch.className = 'small';
    watch.textContent = 'Watch';
    watch.onclick = (event) => { event.stopPropagation(); start('replay ' + rep.file); };
    replayCell(row, '').appendChild(watch);
    row.onclick = () => previewReplay(rep.file);
    table.appendChild(row);
  }
}
async function previewReplay(file) {
  stopReplayPlay();
  replayFile = file;
  replayTerrain = null;
  const info = document.getElementById('replays-info');
  info.textContent = 'loading ' + file + ' ...';
  const tr = await (await fetch('/replay_terrain', { method: 'POST', body: file })).json();
  if (file !== replayFile) return;
  if (!tr.ok) {
    info.textContent = tr.error;
    document.getElementById('replay-preview').style.display = 'none';
    replayFile = null;
    return;
  }
  info.textContent = file;
  replayTerrain = tr;
  const slider = document.getElementById('replay-slider');
  slider.max = 0;
  slider.value = 0;
  document.getElementById('replay-preview').style.display = 'block';
  requestReplayFrame();
}
function requestReplayFrame() {
  if (replayFile === null) return;
  if (replayInFlight) {
    replayPending = true;
    return;
  }
  fetchReplayFrame();
}
async function fetchReplayFrame() {
  replayInFlight = true;
  replayPending = false;
  const file = replayFile;
  const slider = document.getElementById('replay-slider');
  try {
    const body = file + ' ' + slider.value;
    const r = await (await fetch('/replay_overview', { method: 'POST', body: body })).json();
    if (file === replayFile) {
      if (!r.ok) {
        document.getElementById('replays-info').textContent = r.error;
        stopReplayPlay();
      } else {
        slider.max = r.duration_ms;
        document.getElementById('replay-time').textContent =
          formatReplayMs(r.position_ms) + ' / ' + formatReplayMs(r.duration_ms);
        drawWatchFrame(r, document.getElementById('replay-map'), replayTerrain);
      }
    }
  } finally {
    replayInFlight = false;
  }
  if (replayPending && replayFile !== null) fetchReplayFrame();
}
function stopReplayPlay() {
  if (replayTimer !== null) clearInterval(replayTimer);
  replayTimer = null;
  document.getElementById('replay-play').innerHTML = '&#9654;';
}
function toggleReplayPlay() {
  if (replayTimer !== null || replayFile === null) {
    stopReplayPlay();
    return;
  }
  const slider = document.getElementById('replay-slider');
  if (Number(slider.value) >= Number(slider.max)) slider.value = 0;
  document.getElementById('replay-play').innerHTML = '&#9208;';
  replayTimer = setInterval(() => {
    const next = Number(slider.value) + replayStepMs;
    if (next >= Number(slider.max)) {
      slider.value = slider.max;
      stopReplayPlay();
    } else {
      slider.value = next;
    }
    requestReplayFrame();
  }, replayStepMs);
}
async function quitPanel() {
  await fetch('/start', { method: 'POST', body: 'quit' });
  document.body.innerHTML = '<h1>panel closed.</h1>';
}
for (const button of document.querySelectorAll('nav button')) {
  button.onclick = () => {
    for (const b of document.querySelectorAll('nav button')) b.classList.remove('active');
    for (const t of document.querySelectorAll('.tab')) t.classList.remove('active');
    button.classList.add('active');
    document.getElementById('tab-' + button.dataset.tab).classList.add('active');
    if (button.dataset.tab === 'replays') loadReplays();
    if (button.dataset.tab === 'model') openModelTab();
  };
}
const modelPresets = {
  front: [[0, 3500, 1600], [0, 0, 1500]],
  back: [[0, -3500, 1600], [0, 0, 1500]],
  right: [[3500, 0, 1600], [0, 0, 1500]],
  left: [[-3500, 0, 1600], [0, 0, 1500]],
  top: [[0, 10, 6000], [0, 0, 1000]],
  three_quarter: [[2500, 2500, 1900], [0, 0, 1500]],
};
let modelRendering = false;
// The model tab's own loadout (the spec's loadout token keys) and in-hand slot, apart from the
// config `values`. The team words mirror world/team_palette.hpp's k_team_names[1..2].
const modelLoadoutKeys = ['melee', 'weapon_1', 'weapon_2', 'weapon_3', 'weapon_4', 'arm_item',
                          'grenade_chassis', 'grenade_payload', 'arm_weapon'];
const modelTeams = [['none', 'none'], ['core', 'CORE'], ['deep', 'DEEP']];
let modelLoadout = null;
let modelInHand = 'default';
function fillModelTeamSelects() {
  for (const id of ['model-team', 'model-flag']) {
    const select = document.getElementById(id);
    if (select.options.length > 0) continue;
    for (const [value, label] of modelTeams) {
      const option = document.createElement('option');
      option.value = value;
      option.textContent = label;
      select.append(option);
    }
  }
}
function modelResetLoadout() {
  const suit = loadoutSuitInfo(document.getElementById('model-suit').value);
  modelLoadout = Object.assign({}, suit.default_loadout);
  modelInHand = 'default';
}
function modelSuitChanged() {
  modelResetLoadout();
  renderModelLoadoutRows();
}
function openModelTab() {
  fillModelTeamSelects();
  if (loadoutTables.suits.length === 0) return;
  if (!modelLoadout) modelResetLoadout();
  renderModelLoadoutRows();
}
// Whether the arm slot can be held: an arm weapon, and no flag in the arm.
function modelArmHoldable() {
  return modelLoadout.arm_item === 'weapon' && modelLoadout.arm_weapon !== 'none' &&
         document.getElementById('model-flag').value === 'none';
}
// An "in hand" radio after `row`'s select, for the spec's in_hand value `slot`.
function modelInHandRadio(row, slot, enabled) {
  const label = document.createElement('label');
  label.className = 'dim';
  const radio = document.createElement('input');
  radio.type = 'radio';
  radio.name = 'model-in-hand';
  radio.id = 'model-in-hand-' + slot;
  radio.checked = modelInHand === slot;
  radio.disabled = !enabled;
  radio.onchange = () => { if (radio.checked) modelInHand = slot; };
  label.append(radio, ' in hand');
  row.append(label);
}
// Rebuilds the loadout rows from modelLoadout with the loadout card's own option filters for the
// chosen suit; a ticked slot that is empty or cannot be held moves the tick to the default slot.
function renderModelLoadoutRows() {
  const parent = document.getElementById('model-loadout-rows');
  if (!modelLoadout) return;
  const suitToken = document.getElementById('model-suit').value;
  const suit = loadoutSuitInfo(suitToken);
  const slotKeys = ['weapon_1', 'weapon_2', 'weapon_3', 'weapon_4'];
  for (let s = suit.slots; s < 4; s++) modelLoadout[slotKeys[s]] = 'none';
  const currentTokens = slotKeys.map(key => modelLoadout[key] || 'none');
  const holdable = {
    melee: true,
    arm: modelArmHoldable(),
  };
  slotKeys.forEach((key, s) => { holdable[key] = s < suit.slots && currentTokens[s] !== 'none'; });
  if (modelInHand !== 'default' && !holdable[modelInHand]) modelInHand = 'default';
  parent.innerHTML = '';
  const rerender = () => renderModelLoadoutRows();
  const defaultRow = document.createElement('div');
  defaultRow.className = 'row';
  const defaultLabel = document.createElement('label');
  defaultLabel.textContent = 'in hand';
  defaultRow.append(defaultLabel);
  modelInHandRadio(defaultRow, 'default', true);
  defaultRow.lastChild.lastChild.textContent = ' default slot';
  parent.append(defaultRow);
  const meleeRow = loadoutSelectRow(
      parent, 'melee', 'melee',
      loadoutTables.melee_weapons.map(m => ({ value: m.token, label: m.name })), rerender,
      modelLoadout, 'model-');
  modelInHandRadio(meleeRow, 'melee', holdable.melee);
  for (let s = 0; s < suit.slots; s++) {
    const options = loadoutWeaponSelectOptions(
        loadoutWeaponOptionsForPosition(suitToken, currentTokens, s));
    const row = loadoutSelectRow(parent, 'slot ' + (s + 1), slotKeys[s], options, rerender,
                                 modelLoadout, 'model-');
    modelInHandRadio(row, slotKeys[s], holdable[slotKeys[s]]);
  }
  loadoutSelectRow(parent, 'arm item', 'arm_item',
                   loadoutTables.arm_items
                       .filter(a => !a.deployable || loadoutDeployableSelectable(suitToken, a.token))
                       .map(a => ({ value: a.token, label: a.name })),
                   rerender, modelLoadout, 'model-');
  loadoutSelectRow(parent, 'grenade chassis', 'grenade_chassis',
                   loadoutTables.chassis.map(c => ({ value: c.token, label: titleCaseToken(c.token) })),
                   rerender, modelLoadout, 'model-');
  loadoutSelectRow(parent, 'grenade payload', 'grenade_payload',
                   loadoutTables.payloads.map(p => ({ value: p.token, label: titleCaseToken(p.token) })),
                   rerender, modelLoadout, 'model-');
  const armRow = loadoutSelectRow(parent, 'arm weapon', 'arm_weapon',
                                  loadoutWeaponSelectOptions(loadoutArmWeaponOptions()), rerender,
                                  modelLoadout, 'model-');
  modelInHandRadio(armRow, 'arm', holdable.arm);
}
function modelPreset(name) {
  const [cameraAt, lookAt] = modelPresets[name];
  for (let i = 0; i < 3; ++i) {
    document.getElementById('model-camera-at-' + i).value = cameraAt[i];
    document.getElementById('model-look-at-' + i).value = lookAt[i];
  }
}
function modelPoint(prefix) {
  return [0, 1, 2].map(i => document.getElementById(prefix + i).value.trim()).join(',');
}
function modelSpecText() {
  const field = id => document.getElementById(id).value.trim();
  const lines = [
    ['suit', field('model-suit')],
    ['suit_model', field('model-suit-model')],
    ['mesh_armor', field('model-mesh-armor')],
    ...modelLoadoutKeys.map(key => [key, (modelLoadout && modelLoadout[key]) || 'default']),
    ['in_hand', modelInHand],
    ['team', field('model-team') || 'none'],
    ['flag', field('model-flag') || 'none'],
    ['body_color', field('model-body-color').replace('#', '').toUpperCase()],
    ['effect_color', field('model-effect-color').replace('#', '').toUpperCase()],
    ['look_yaw', field('model-look-yaw')],
    ['look_pitch', field('model-look-pitch')],
    ['camera_at', modelPoint('model-camera-at-')],
    ['look_at', modelPoint('model-look-at-')],
    ['settle_ms', field('model-settle-ms')],
  ];
  return lines.map(([key, value]) => key + ' = ' + value).join('\n') + '\n';
}
async function renderModel() {
  if (modelRendering) return;
  const status = document.getElementById('model-status');
  const button = document.getElementById('model-render');
  modelRendering = true;
  button.disabled = true;
  status.textContent = 'rendering...';
  const started = performance.now();
  try {
    const response = await fetch('/model_view', { method: 'POST', body: modelSpecText() });
    const text = await response.text();
    if (response.status === 400) {
      status.textContent = text.trim();
    } else {
      let reply = {};
      try { reply = JSON.parse(text); } catch (e) { reply = { error: text.trim() }; }
      if (response.ok && reply.image) {
        document.getElementById('model-view').src = reply.image;
        status.textContent = 'rendered in ' + ((performance.now() - started) / 1000).toFixed(1) + ' s';
      } else {
        status.textContent = reply.error || ('render failed (' + response.status + ')');
      }
    }
  } catch (e) {
    status.textContent = 'request failed: ' + e;
  } finally {
    modelRendering = false;
    button.disabled = false;
  }
}
function applyAdvancedToggle(on) {
  document.body.classList.toggle('show-advanced', on);
}
{
  const advancedToggle = document.getElementById('advanced-toggle');
  try {
    advancedToggle.checked = localStorage.getItem('unbound.advanced') === '1';
  } catch (e) {
    advancedToggle.checked = false;
  }
  applyAdvancedToggle(advancedToggle.checked);
  advancedToggle.onchange = () => {
    try {
      localStorage.setItem('unbound.advanced', advancedToggle.checked ? '1' : '0');
    } catch (e) {
    }
    applyAdvancedToggle(advancedToggle.checked);
  };
}
// -- First-start wizard and player nameplate. Each wizard step posts its answers at once (a
// browser closed mid-way leaves a usable set) and advances only on a 200.
let playersState = { active: null, players: [] };
function showSetupStep(id) {
  document.getElementById('setup-wizard').classList.add('open');
  document.getElementById('setup-resume').style.display = 'none';
  for (const step of document.querySelectorAll('.setup-step')) step.classList.remove('active');
  document.getElementById(id).classList.add('active');
  document.getElementById('setup-status').textContent = '';
}
function closeSetupWizard() {
  document.getElementById('setup-wizard').classList.remove('open');
}
function openSetupWizard() {
  document.getElementById('player-menu').classList.remove('open');
  document.getElementById('setup-name').value = '';
  showSetupStep('setup-step-player');
}
async function setupPost(path, body) {
  const r = await fetch(path, { method: 'POST', body: body });
  const text = await r.text();
  if (!r.ok) document.getElementById('setup-status').textContent = text;
  return r.ok ? text : null;
}
async function setupPlayerNext() {
  const body = 'name=' + document.getElementById('setup-name').value.replace(/[\r\n]/g, ' ') +
    '\nsuit=' + document.getElementById('setup-suit').value.toUpperCase() +
    '\neffect=' + document.getElementById('setup-effect').value.toUpperCase() + '\n';
  if ((await setupPost('/setup/player', body)) === null) return;
  await loadPlayers();
  setupDisplayModeChanged();
  showSetupStep('setup-step-display');
}
function setupScreenSize() {
  const ratio = window.devicePixelRatio || 1;
  return [Math.round(screen.width * ratio), Math.round(screen.height * ratio)];
}
function setupDisplayModeChanged() {
  const windowed = document.getElementById('setup-window-mode').value === 'windowed';
  document.getElementById('setup-resolution').disabled = !windowed;
  const size = setupScreenSize();
  document.getElementById('setup-screen-size').textContent =
    windowed ? '' : 'screen: ' + size[0] + 'x' + size[1];
}
async function setupDisplayNext() {
  const mode = document.getElementById('setup-window-mode').value;
  let size = setupScreenSize();
  if (mode === 'windowed') {
    size = document.getElementById('setup-resolution').value.split('x').map(Number);
  }
  const body = 'width=' + size[0] + '\nheight=' + size[1] + '\nwindow_mode=' + mode +
    '\ndetail=' + document.getElementById('setup-detail').value + '\n';
  if ((await setupPost('/setup/display', body)) === null) return;
  showSetupStep('setup-step-keys');
}
async function setupKeys(scheme) {
  if ((await setupPost('/setup/keys', scheme)) === null) return;
  showSetupStep('setup-step-tutorial');
}
async function setupKeysManual() {
  if ((await setupPost('/setup/keys', 'advanced')) === null) return;
  closeSetupWizard();
  await load();
  document.querySelector('nav button[data-tab="bindings"]').click();
  document.getElementById('setup-resume').style.display = 'inline-block';
}
async function setupFinish(choice) {
  const text = await setupPost('/setup/finish', choice);
  if (text === null) return;
  closeSetupWizard();
  document.getElementById('status').textContent = text;
  await load();
}
async function loadPlayers() {
  playersState = await (await fetch('/players')).json();
  const plate = document.getElementById('player-plate');
  const active = playersState.players.find(p => p.config === playersState.active);
  if (active) {
    plate.textContent = active.name;
    plate.style.color = active.color;
    plate.style.borderColor = active.effect;
  } else {
    plate.textContent = 'no player';
    plate.style.color = '#FFFFFF';
    plate.style.borderColor = '#888888';
  }
  document.getElementById('player-edit-open').style.display = active ? 'block' : 'none';
  const list = document.getElementById('player-menu-list');
  list.innerHTML = '';
  for (const player of playersState.players) {
    if (player.config === playersState.active) continue;
    const button = document.createElement('button');
    button.className = 'small entry';
    button.textContent = player.name + ' (' + player.config + ')';
    button.style.color = player.color;
    button.onclick = () => selectPlayer(player.config);
    list.append(button);
  }
}
function togglePlayerMenu() {
  document.getElementById('player-menu').classList.toggle('open');
  document.getElementById('player-edit').classList.remove('open');
}
async function selectPlayer(config) {
  const r = await fetch('/players/select', { method: 'POST', body: config });
  if (!r.ok) {
    document.getElementById('status').textContent = await r.text();
    return;
  }
  location.reload();
}
function openPlayerEdit() {
  const active = playersState.players.find(p => p.config === playersState.active);
  if (!active) return;
  document.getElementById('player-edit-name').value = active.name;
  document.getElementById('player-edit-suit').value = active.color;
  document.getElementById('player-edit-effect').value = active.effect;
  document.getElementById('player-edit').classList.add('open');
}
async function savePlayerEdit() {
  const name = playersState.active;
  if (name === null) return;
  const path = '/configs/player/' + name;
  const text = await (await fetch(path)).text();
  const replacements = {
    player_name: document.getElementById('player-edit-name').value.replace(/[\r\n]/g, ' '),
    player_color: document.getElementById('player-edit-suit').value.toUpperCase(),
    effect_color: document.getElementById('player-edit-effect').value.toUpperCase(),
  };
  const seen = {};
  const lines = text.split('\n').map(line => {
    const eq = line.indexOf('=');
    if (eq < 0 || line.trim().startsWith('#')) return line;
    const key = line.slice(0, eq).trim();
    if (!(key in replacements)) return line;
    seen[key] = true;
    return key + ' = ' + replacements[key];
  });
  for (const key in replacements) {
    if (!seen[key]) lines.push(key + ' = ' + replacements[key]);
  }
  const r = await fetch(path, { method: 'POST', body: lines.join('\n') });
  document.getElementById('status').textContent = await r.text();
  document.getElementById('player-edit').classList.remove('open');
  document.getElementById('player-menu').classList.remove('open');
  await loadPlayers();
  await load();
}
async function initSetup() {
  await loadPlayers();
  const setup = await (await fetch('/setup')).json();
  if (setup.needed) showSetupStep('setup-step-player');
}
document.querySelector('nav button').click();
load();
initSetup();
</script>
</body></html>
)HTML";

struct Request {
    std::string method;
    std::string target;
    std::string body;
};

// Reads one HTTP/1.1 request (headers + Content-Length body) off a socket
// with a receive timeout already set. Returns false on timeout/overrun/close.
bool readRequest(platform::SocketHandle fd, Request* out) {
    std::string data;
    std::size_t header_end = std::string::npos;
    char buf[4096];
    while (true) {
        header_end = data.find("\r\n\r\n");
        if (header_end != std::string::npos) break;
        platform::SocketSSize const n =
            ::recv(fd, platform::recvBuffer(buf), platform::bufferLen(sizeof(buf)), 0);
        if (n <= 0) return false;
        data.append(buf, static_cast<std::size_t>(n));
        if (data.size() > k_max_request_bytes) return false;
    }
    std::size_t const line_end = data.find("\r\n");
    std::istringstream line(data.substr(0, line_end));
    line >> out->method >> out->target;
    if (out->method.empty() || out->target.empty()) return false;
    std::size_t content_length = 0;
    {
        std::string lowered = data.substr(0, header_end);
        for (char& c : lowered) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::size_t const pos = lowered.find("content-length:");
        if (pos != std::string::npos) {
            content_length = static_cast<std::size_t>(
                std::strtoul(lowered.c_str() + pos + std::strlen("content-length:"), nullptr, 10));
            if (content_length > k_max_request_bytes) return false;
        }
    }
    std::size_t const body_start = header_end + 4;
    while (data.size() - body_start < content_length) {
        platform::SocketSSize const n =
            ::recv(fd, platform::recvBuffer(buf), platform::bufferLen(sizeof(buf)), 0);
        if (n <= 0) return false;
        data.append(buf, static_cast<std::size_t>(n));
        if (data.size() > k_max_request_bytes) return false;
    }
    out->body = data.substr(body_start, content_length);
    return true;
}

// ISSUE 26-10-18-07 Config server sends each response with one unchecked send()
void respond(platform::SocketHandle fd, char const* status, char const* content_type,
             std::string const& body) {
    std::ostringstream out;
    out << "HTTP/1.1 " << status << "\r\nContent-Type: " << content_type
        << "\r\nContent-Length: " << body.size() << "\r\nConnection: close\r\n\r\n"
        << body;
    std::string const text = out.str();
    (void)::send(fd, platform::sendBuffer(text.data()), platform::bufferLen(text.size()),
                 platform::k_send_no_signal);
}

std::string trimmed(std::string const& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) --end;
    return s.substr(begin, end - begin);
}

// GET/POST /config's "merged current selection" convenience view: whatever
// the six active domain files resolve to, as one full-format blob.
std::string mergedConfigText(std::string const& config_dir) {
    return serializeGameConfig(loadGameConfigFromDomains(config_dir, nullptr));
}

std::string jsonString(std::string const& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    constexpr char k_hex_digits[] = "0123456789abcdef";
                    out += "\\u00";
                    out += k_hex_digits[(static_cast<unsigned char>(c) >> 4) & 0xF];
                    out += k_hex_digits[static_cast<unsigned char>(c) & 0xF];
                } else {
                    out += c;
                }
        }
    }
    out += "\"";
    return out;
}

// GET /configs: {domain: [discovered names...]}.
std::string configsJson(std::string const& config_dir) {
    std::ostringstream out;
    out << "{";
    bool first_domain = true;
    for (ConfigSection const domain : allConfigSections()) {
        if (!first_domain) out << ",";
        first_domain = false;
        out << jsonString(std::string(configSectionName(domain))) << ":[";
        std::vector<std::string> const names = discoverConfigNames(config_dir, domain);
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (i != 0) out << ",";
            out << jsonString(names[i]);
        }
        out << "]";
    }
    out << "}";
    return out.str();
}

// GET /configs/active: {domain: active name} for all six domains, from readActiveSelection.
std::string activeSelectionJson(std::string const& config_dir) {
    std::map<ConfigSection, std::string> const selection = readActiveSelection(config_dir);
    std::ostringstream out;
    out << "{";
    bool first = true;
    for (ConfigSection const domain : allConfigSections()) {
        if (!first) out << ",";
        first = false;
        out << jsonString(std::string(configSectionName(domain))) << ":"
            << jsonString(selection.at(domain));
    }
    out << "}";
    return out.str();
}

// GET /crosshairs: ["default","mine",...] -- discoverCrosshairNames's own sorted, de-duplicated,
// "default"-always-included contract.
std::string crosshairsJson(std::string const& config_dir) {
    std::ostringstream out;
    out << "[";
    std::vector<std::string> const names = discoverCrosshairNames(config_dir);
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i != 0) out << ",";
        out << jsonString(names[i]);
    }
    out << "]";
    return out.str();
}

// GET /crosshair_selectors: the browser's own copy of the crosshair cascade
// (render/hud_layout.hpp's crosshairCandidates), one row per weapon::WeaponType but k_none, in enum
// order.
std::string crosshairSelectorsJson() {
    std::ostringstream out;
    out << "{\"weapons\":[";
    bool first_weapon = true;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (type == weapon::WeaponType::k_none) continue;
        if (!first_weapon) out << ",";
        first_weapon = false;
        weapon::WeaponDescription const& spec = weapon::describe(type);
        out << "{\"token\":" << jsonString(std::string(weapon::name(type)))
            << ",\"family\":" << jsonString(std::string(weapon::describe(type).family))
            << ",\"kind\":";
        if (spec.firing.pellets > 0) {
            out << jsonString(std::string(weapon::name(weapon::projectile(spec.type))));
        } else {
            out << "null";
        }
        out << ",\"name\":" << jsonString(std::string(spec.display_name)) << "}";
    }
    out << "]}";
    return out.str();
}

// weapon::WeaponCategoryType/weapon::DamageProfile carry no physics-owned config token of their own
// (unlike weapon::WeaponType/ ArmItem/weapon::ImpactBehavior/weapon::PayloadType) -- these two
// mirror the enumerators' own names for loadoutTablesJson's "category"/"profile" fields only.
std::string_view slotCategoryToken(weapon::WeaponCategoryType category) {
    return weapon::name(category);
}

std::string_view damageProfileToken(weapon::DamageProfile profile) {
    switch (profile) {
        case weapon::DamageProfile::k_explosive:
            return "explosive";
        case weapon::DamageProfile::k_direct_impact:
            return "direct_impact";
        case weapon::DamageProfile::k_sustained:
            return "sustained";
        case weapon::DamageProfile::k_alpha:
            return "alpha";
        default:  // k_none: an unrated row
            return "none";
    }
}

// GET /loadout_tables: the browser panel's own copy of the suit/weapon/
// melee/arm-item/grenade tables the in-game loadout screen reads, built entirely from
// unbound/game/loadout_stats.hpp's loadoutStats/weaponStats, the suit table's
// suit::describe(suit).capacity, unbound/common/weapon/melee_table.hpp's meleeOf and
// physics/flag.hpp's armCanHandleFlag -- no number typed here.
// ISSUE 26-09-26-05 Hand-written suit lists should read suit::k_suits
std::string loadoutTablesJson() {
    std::ostringstream out;
    out << "{\"suits\":[";
    bool first_suit = true;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        if (!first_suit) out << ",";
        first_suit = false;
        LoadoutStats const stats = loadoutStats(defaultLoadout(suit));
        suit::WeaponCapacity const cap = suit::describe(suit).capacity;
        out << "{\"token\":" << jsonString(std::string(suit::name(suit)))
            << ",\"name\":" << jsonString(std::string(suit::displayName(suit)))
            << ",\"hitpoints\":" << stats.armor_max << ",\"shield\":" << stats.shield_max
            << ",\"energy\":" << stats.energy_max << ",\"regen\":" << stats.energy_regen_per_s
            << ",\"mass_kg\":" << stats.mass_kg << ",\"thrusters\":" << stats.thruster_count
            << ",\"grenades\":" << static_cast<int>(suit::describe(suit).grenades)
            << ",\"slots\":" << static_cast<int>(stats.weapon_slot_count) << ",\"capacity\":{"
            << "\"sidearm\":" << static_cast<int>(cap.sidearm)
            << ",\"small\":" << static_cast<int>(cap.small)
            << ",\"medium\":" << static_cast<int>(cap.medium)
            << ",\"large\":" << static_cast<int>(cap.large) << "}";
        app::LoadoutTokens const defaults = app::loadoutTokens(defaultLoadout(suit));
        out << ",\"default_loadout\":{\"melee\":" << jsonString(defaults.melee)
            << ",\"weapon_1\":" << jsonString(defaults.weapon_1)
            << ",\"weapon_2\":" << jsonString(defaults.weapon_2)
            << ",\"weapon_3\":" << jsonString(defaults.weapon_3)
            << ",\"weapon_4\":" << jsonString(defaults.weapon_4)
            << ",\"arm_item\":" << jsonString(defaults.arm_item)
            << ",\"grenade_chassis\":" << jsonString(defaults.grenade_chassis)
            << ",\"grenade_payload\":" << jsonString(defaults.grenade_payload)
            << ",\"arm_weapon\":" << jsonString(defaults.arm_weapon) << "}}";
    }
    out << "],\"weapons\":[";
    bool first_weapon = true;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        // `weaponStats`' own \pre requires `pellets > 0` -- every melee-category row (the blade,
        // the shock lance) has none, so this list excludes the whole
        // category the same way it already excluded `k_melee`, plus an arm throwable
        // (`weapon::isArmThrowable`)/`k_none`. The melee-category rows get their own
        // "melee_weapons" list below instead.
        if (weapon::describe(type).category == weapon::WeaponCategoryType::k_melee ||
            weapon::isArmItemWeapon(type) || type == weapon::WeaponType::k_none) {
            continue;
        }
        if (!first_weapon) out << ",";
        first_weapon = false;
        WeaponStats const w = weaponStats(type);
        out << "{\"token\":" << jsonString(std::string(weapon::name(type)))
            << ",\"name\":" << jsonString(std::string(w.name))
            << ",\"category\":" << jsonString(std::string(slotCategoryToken(w.category)))
            << ",\"profile\":" << jsonString(std::string(damageProfileToken(w.profile)))
            << ",\"dps\":" << w.dps << ",\"shot_damage\":" << w.shot_damage
            << ",\"knockback_ns\":" << w.knockback_ns << ",\"rate\":" << w.shots_per_second
            << ",\"speed_kph\":" << w.muzzle_speed_kph << ",\"splash_m\":" << w.splash_radius_m
            << ",\"magazine\":" << static_cast<int>(w.magazine)
            << ",\"reload_s\":" << w.magazine_reload_s
            << ",\"arm_only\":" << (w.arm_only ? "true" : "false") << "}";
    }
    // The melee slot's own choice list -- every row whose own catalogue
    // category is melee, EXCLUDING an arm throwable (`weapon::isArmThrowable`)/`k_none` (both also
    // carry the neutral `weapon::WeaponCategoryType::k_melee` filler value on their own row,
    // without being real melee-slot occupants -- see their own rows' comments in weapon_table.hpp;
    // today the remaining set is exactly the blade and the shock lance), token/name plus the shock
    // branch's own numbers (energy_cost/shock_damage_percent/overcharge_s), 0 for the blade's own
    // `shock == false` row.
    out << "],\"melee_weapons\":[";
    bool first_melee = true;
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.category != weapon::WeaponCategoryType::k_melee) continue;
        if (weapon::isArmItemWeapon(row.type) || row.type == weapon::WeaponType::k_none) continue;
        if (!first_melee) out << ",";
        first_melee = false;
        weapon::Melee const& spec = meleeOf(row.type);
        double const overcharge_s = static_cast<double>(toNanos(k_overcharge_ns)) * 1e-9;
        out << "{\"token\":" << jsonString(std::string(weapon::name(row.type)))
            << ",\"name\":" << jsonString(std::string(row.display_name))
            << ",\"shock\":" << (meleeIsShock(row.type) ? "true" : "false")
            << ",\"energy_cost\":" << spec.energy_cost << ",\"shock_damage_percent\":"
            << (meleeIsShock(row.type) ? k_shock_damage_percent_of_energy : 0)
            << ",\"overcharge_s\":" << (meleeIsShock(row.type) ? overcharge_s : 0.0)
            << ",\"armor_damage\":" << meleeHitArmorDamage(row.type)
            << ",\"knockback_ns\":" << spec.hit_impulse.numerical_value_in(kg * m / s) << "}";
    }
    out << "],\"arm_items\":[";
    bool first_arm_item = true;
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret,
                               ArmItem::k_marker_turret, ArmItem::k_weapon, ArmItem::k_grapple}) {
        if (!first_arm_item) out << ",";
        first_arm_item = false;
        out << "{\"token\":" << jsonString(std::string(armItemToken(item)))
            << ",\"name\":" << jsonString(std::string(armItemName(item)))
            << ",\"flag_capable\":" << (armCanHandleFlag(item) ? "true" : "false")
            << ",\"deployable\":" << (isDeployableArmItem(item) ? "true" : "false");
        if (isDeployableArmItem(item)) {
            out << ",\"deployable_label\":{";
            bool first_label = true;
            for (suit::SuitType const suit :
                 {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
                if (!first_label) out << ",";
                first_label = false;
                out << jsonString(std::string(suit::name(suit))) << ":"
                    << jsonString(std::string(deployableLabel(suit, item)));
            }
            out << "}";
        }
        out << ",\"capacity\":{";
        bool first_capacity = true;
        for (suit::SuitType const suit :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            if (!first_capacity) out << ",";
            first_capacity = false;
            out << jsonString(std::string(suit::name(suit))) << ":"
                << static_cast<int>(armCapacity(suit, item));
        }
        out << "}}";
    }
    out << "],\"chassis\":[";
    bool first_chassis = true;
    for (weapon::ImpactBehavior const chassis :
         {weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
          weapon::ImpactBehavior::k_sticky, weapon::ImpactBehavior::k_hover,
          weapon::ImpactBehavior::k_placed}) {
        if (!first_chassis) out << ",";
        first_chassis = false;
        out << "{\"token\":" << jsonString(std::string(weapon::name(chassis)))
            << ",\"description\":" << jsonString(grenadeChassisDescription(chassis)) << "}";
    }
    out << "],\"payloads\":[";
    bool first_payload = true;
    for (weapon::PayloadType const payload : armThrowPayloads()) {
        if (!first_payload) out << ",";
        first_payload = false;
        out << "{\"token\":" << jsonString(std::string(weapon::name(payload)))
            << ",\"description\":" << jsonString(grenadePayloadDescription(payload)) << "}";
    }
    out << "],\"grenade_blasts\":[";
    bool first_blast = true;
    for (weapon::ImpactBehavior const chassis : armThrowBehaviors()) {
        for (weapon::PayloadType const payload : armThrowPayloads()) {
            if (!first_blast) out << ",";
            first_blast = false;
            out << "{\"chassis\":" << jsonString(std::string(weapon::name(chassis)))
                << ",\"payload\":" << jsonString(std::string(weapon::name(payload)))
                << ",\"line\":" << jsonString(grenadeBlastLine(chassis, payload)) << "}";
        }
    }
    out << "],\"default_deployable\":" << jsonString(std::string(armItemToken(defaultDeployable())))
        << ",\"warning\":" << jsonString(std::string(k_arm_flag_warning)) << "}";
    return out.str();
}

// Splits "/crosshairs/<name>" into `name`. False on anything else (missing segment, nested path).
bool parseCrosshairsPath(std::string const& target, std::string* name) {
    static constexpr std::string_view k_prefix = "/crosshairs/";
    if (target.rfind(k_prefix, 0) != 0) return false;
    std::string const rest = target.substr(k_prefix.size());
    if (rest.empty() || rest.find('/') != std::string::npos) return false;
    *name = rest;
    return true;
}

// Splits "/configs/<domain>/<name>" into its two path segments. False on
// anything else (missing segment, extra nesting) -- the caller 404s.
bool parseConfigsPath(std::string const& target, std::string* domain, std::string* name) {
    static constexpr std::string_view k_prefix = "/configs/";
    if (target.rfind(k_prefix, 0) != 0) return false;
    std::string const rest = target.substr(k_prefix.size());
    std::size_t const slash = rest.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= rest.size()) return false;
    if (rest.find('/', slash + 1) != std::string::npos) return false;  // no nested paths
    *domain = rest.substr(0, slash);
    *name = rest.substr(slash + 1);
    return true;
}

// Parses active.cfg-format text ("domain = name" per line) into a full
// six-domain selection, defaulting every domain to "default" first so a
// partial body still yields a complete selection to write.
std::map<ConfigSection, std::string> parseActiveSelectionText(std::string const& text) {
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) selection[domain] = "default";
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        std::string const stripped = trimmed(line);
        if (stripped.empty() || stripped[0] == '#') continue;
        std::size_t const eq = stripped.find('=');
        if (eq == std::string::npos) continue;
        std::optional<ConfigSection> const domain =
            configSectionFromName(trimmed(stripped.substr(0, eq)));
        std::string const name = trimmed(stripped.substr(eq + 1));
        if (domain.has_value() && isValidConfigName(name)) selection[*domain] = name;
    }
    return selection;
}

// "ip" or "ip:port" -> host + port (default from the config file).
void splitAddress(std::string const& address, int default_port, std::string* host, int* port) {
    std::size_t const colon = address.rfind(':');
    if (colon == std::string::npos) {
        *host = address;
        *port = default_port;
        return;
    }
    *host = address.substr(0, colon);
    *port = std::atoi(address.c_str() + colon + 1);
    if (*port <= 0 || *port > 65535) *port = default_port;
}

// The Play tab's server query: fire a k_server_info_request at the address and
// wait briefly for the out-of-band answer. Plain-text result for the page.
std::string queryGameServer(std::string const& address, int default_port) {
    std::string host;
    int port = 0;
    splitAddress(trimmed(address), default_port, &host, &port);
    if (host.empty()) return "no address given\n";
    try {
        UdpChannel channel;
        channel.connectTo(host, static_cast<std::uint16_t>(port));
        channel.send(encodeServerInfoRequest());
        for (int i = 0; i < 40; ++i) {  // ~400ms budget
            for (auto const& [from, datagram] : channel.receive()) {
                try {
                    if (messageType(datagram) != MessageType::k_server_info) continue;
                    return serverInfoText(decodeServerInfo(datagram));
                } catch (std::exception const&) {
                    // stray datagram: keep waiting
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return "offline: no answer from " + host + ":" + std::to_string(port) + "\n";
    } catch (std::exception const& e) {
        return std::string("query failed: ") + e.what() + "\n";
    }
}

// The browser watch view's own colour: world/team_palette.hpp's canonical effect colour of the team
// (k_no_team_colors.effect for team 0 and any other team that is not numbered), rendered
// "#rrggbb" -- the canonical colours the HUD minimap's rings and the spawn zones draw, never a
// second table.
std::string overviewAgentColorHex(std::uint8_t team_id) {
    Color const c = canonicalTeamColors(team_id).value_or(k_no_team_colors).effect;
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", static_cast<unsigned>(c.r),
                  static_cast<unsigned>(c.g), static_cast<unsigned>(c.b));
    return std::string(buf);
}

// The page's `overviewProjectileRgb` JS array, one `[r, g, b]` row per weapon::ProjectileType byte
// in ascending order: unbound/common/weapon/projectile_palette.hpp's projectileHue bytes, the
// "0-255 per channel" shape the JS side already expects, never a second, hand-duplicated table.
std::string overviewProjectileRgbJs() {
    std::ostringstream out;
    for (std::size_t kind = 0; kind < toUnderlying(weapon::ProjectileType::k_count); ++kind) {
        if (kind != 0) out << ", ";
        Color const c = projectileHue(static_cast<weapon::ProjectileType>(kind));
        out << "[" << static_cast<int>(c.r) << ", " << static_cast<int>(c.g) << ", "
            << static_cast<int>(c.b) << "]";
    }
    return out.str();
}

// The served page: k_page with its `overviewProjectileRgb` marker filled in from the leaf above
// and the logo (logo_svg.hpp) put in place of its marker.
// Computed once (the palette is compile-time data), not per-request.
std::string const& pageHtml() {
    static std::string const k_page_html = [] {
        std::string text = k_page;
        std::string const marker = "/*__OVERVIEW_PROJECTILE_RGB__*/";
        std::size_t const pos = text.find(marker);
        if (pos != std::string::npos) text.replace(pos, marker.size(), overviewProjectileRgbJs());
        std::string const logo_marker = "<!--__LOGO_SVG__-->";
        std::size_t const logo_pos = text.find(logo_marker);
        if (logo_pos != std::string::npos) text.replace(logo_pos, logo_marker.size(), k_logo_svg);
        return text;
    }();
    return k_page_html;
}

// `{"ok":true,"tick_ns":N,"map_w_mm":N,"map_d_mm":N,"agents":[...],"shots":[...],"blasts":[...],
// "flags":[...]}` -- the Play tab's watch canvas draws directly from this, at whatever tick rate
// it polls at.
std::string overviewJson(OverviewFrame const& frame) {
    std::ostringstream out;
    out << "{\"ok\":true,\"tick_ns\":" << frame.tick_ns << ",\"map_w_mm\":" << frame.map_width_mm
        << ",\"map_d_mm\":" << frame.map_depth_mm << ",\"agents\":[";
    for (std::size_t i = 0; i < frame.agents.size(); ++i) {
        if (i != 0) out << ",";
        OverviewAgent const& agent = frame.agents[i];
        out << "{\"id\":" << agent.agent_id << ",\"x\":" << agent.x_mm << ",\"y\":" << agent.y_mm
            << ",\"hx\":" << agent.heading_milli_x << ",\"hy\":" << agent.heading_milli_y
            << ",\"team\":" << static_cast<int>(agent.team_id)
            << ",\"suit\":" << static_cast<int>(agent.suit)
            << ",\"color\":" << jsonString(overviewAgentColorHex(agent.team_id)) << "}";
    }
    out << "],\"shots\":[";
    for (std::size_t i = 0; i < frame.shots.size(); ++i) {
        if (i != 0) out << ",";
        OverviewShot const& shot = frame.shots[i];
        out << "{\"x\":" << shot.x_mm << ",\"y\":" << shot.y_mm
            << ",\"kind\":" << static_cast<int>(shot.kind) << "}";
    }
    out << "],\"blasts\":[";
    for (std::size_t i = 0; i < frame.blasts.size(); ++i) {
        if (i != 0) out << ",";
        OverviewBlast const& blast = frame.blasts[i];
        out << "{\"x\":" << blast.x_mm << ",\"y\":" << blast.y_mm << ",\"r\":" << blast.radius_mm
            << ",\"age_ns\":" << blast.age_ns << ",\"kind\":" << static_cast<int>(blast.kind)
            << "}";
    }
    out << "],\"flags\":[";
    for (std::size_t i = 0; i < frame.flags.size(); ++i) {
        if (i != 0) out << ",";
        OverviewFlag const& flag = frame.flags[i];
        out << "{\"x\":" << flag.x_mm << ",\"y\":" << flag.y_mm << ",\"sx\":" << flag.stand_x_mm
            << ",\"sy\":" << flag.stand_y_mm << ",\"team\":" << static_cast<int>(flag.team_id)
            << ",\"home\":" << (flag.at_home ? 1 : 0)
            << ",\"color\":" << jsonString(overviewAgentColorHex(flag.team_id)) << "}";
    }
    out << "]}";
    return out.str();
}

// `{"ok":true,"map_w_mm":N,"map_d_mm":N,"cols":N,"rows":N,"shade_hex":"<2*cols*rows hex chars>"}`.
std::string overviewTerrainJson(OverviewTerrain const& terrain) {
    std::ostringstream out;
    out << "{\"ok\":true,\"map_w_mm\":" << terrain.map_width_mm
        << ",\"map_d_mm\":" << terrain.map_depth_mm << ",\"cols\":" << terrain.cols
        << ",\"rows\":" << terrain.rows << ",\"shade_hex\":\"";
    char buf[3];
    for (std::uint8_t const shade : terrain.shade) {
        std::snprintf(buf, sizeof(buf), "%02x", shade);
        out << buf;
    }
    out << "\"}";
    return out.str();
}

// `{"ok":false,"error":"..."}` -- `error_text` is the same wording queryGameServer's plain-text
// answer would give (trailing newline stripped), so the panel's watch info line reads the same
// whether it came from /query or from here.
std::string overviewFailureJson(std::string error_text) {
    while (!error_text.empty() && error_text.back() == '\n') error_text.pop_back();
    return "{\"ok\":false,\"error\":" + jsonString(error_text) + "}";
}

// Shared by queryOverview/queryOverviewTerrain: splitAddress + the same out-of-band wait loop
// queryGameServer uses, generalized over the request/reply message types and a decode-to-JSON
// callback so each caller only names its own wire pair. `budget_polls` * 10ms is the wait budget
// (20 => ~200ms for /overview, 40 => ~400ms for /overview_terrain, matching /query's own).
std::string queryOutOfBand(
    std::string const& address, int default_port, std::vector<std::byte> const& request,
    MessageType want, int budget_polls,
    std::function<std::string(std::vector<std::byte> const&)> const& on_reply) {
    std::string host;
    int port = 0;
    splitAddress(trimmed(address), default_port, &host, &port);
    if (host.empty()) return overviewFailureJson("no address given");
    try {
        UdpChannel channel;
        channel.connectTo(host, static_cast<std::uint16_t>(port));
        channel.send(request);
        for (int i = 0; i < budget_polls; ++i) {
            for (auto const& [from, datagram] : channel.receive()) {
                try {
                    if (messageType(datagram) != want) continue;
                    return on_reply(datagram);
                } catch (std::exception const&) {
                    // stray datagram: keep waiting
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return overviewFailureJson("offline: no answer from " + host + ":" + std::to_string(port));
    } catch (std::exception const& e) {
        return overviewFailureJson(std::string("query failed: ") + e.what());
    }
}

std::string queryOverview(std::string const& address, int default_port) {
    return queryOutOfBand(address, default_port, encodeOverviewRequest(), MessageType::k_overview,
                          /*budget_polls=*/20, [](std::vector<std::byte> const& datagram) {
                              return overviewJson(decodeOverview(datagram));
                          });
}

std::string queryOverviewTerrain(std::string const& address, int default_port) {
    return queryOutOfBand(address, default_port, encodeOverviewTerrainRequest(),
                          MessageType::k_overview_terrain, /*budget_polls=*/40,
                          [](std::vector<std::byte> const& datagram) {
                              return overviewTerrainJson(decodeOverviewTerrain(datagram));
                          });
}

std::optional<StartAction> parseStartAction(std::string const& body) {
    std::string const text = trimmed(body);
    if (text == "local") return StartAction{StartAction::Mode::k_local, {}, {}};
    if (text == "host") return StartAction{StartAction::Mode::k_host, {}, {}};
    if (text == "serve") return StartAction{StartAction::Mode::k_serve, {}, {}};
    if (text == "tutorial") return StartAction{StartAction::Mode::k_tutorial, {}, {}};
    if (text.rfind("connect ", 0) == 0) {
        std::string const address = trimmed(text.substr(std::strlen("connect ")));
        if (address.empty()) return std::nullopt;
        return StartAction{StartAction::Mode::k_connect, address, {}};
    }
    if (text == "replay") return StartAction{StartAction::Mode::k_replay, {}, {}};
    if (text.rfind("replay ", 0) == 0) {
        return StartAction{
            StartAction::Mode::k_replay, {}, trimmed(text.substr(std::strlen("replay ")))};
    }
    return std::nullopt;
}

/// \brief What identifies one version of a replay file on disk: its size and modification time.
struct ReplayFileStamp {
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type modified{};
    bool operator==(ReplayFileStamp const&) const = default;
};

/// \brief One cached `scanReplay` result: the stamp it was taken at, and the scan or the reason
///   the file could not be scanned.
struct CachedReplayScan {
    ReplayFileStamp stamp;
    std::optional<replay::ReplayScan> scan;
    std::string error;
};

/// \brief The one replay kept open for previews: its name, stamp, reader and map.
struct OpenReplay {
    std::string file;
    ReplayFileStamp stamp;
    std::unique_ptr<replay::ReplayReader> reader;
    std::unique_ptr<GameMap> map;
};

/// \brief The panel's replay state across requests: the directories, the scan cache and the
///   open preview.
struct ReplayPanel {
    std::string replays_dir;
    std::string maps_dir;
    std::map<std::string, CachedReplayScan> scans;
    std::optional<OpenReplay> open;
};

/// \brief `{"ok":false,"error":"bad replay name"}`.
std::string badReplayNameJson() { return overviewFailureJson("bad replay name"); }

/// \brief The directory the replay routes read: the panel's own, or
///   platform::resolveRuntimePath("replays") (re-resolved per request) when it is empty.
std::filesystem::path replaysDirectory(ReplayPanel const& panel) {
    if (!panel.replays_dir.empty()) return panel.replays_dir;
    return platform::resolveRuntimePath("replays");
}

/// \brief The size and modification time of `path`; nullopt when either cannot be read.
std::optional<ReplayFileStamp> stampOf(std::filesystem::path const& path) {
    std::error_code ec;
    std::uintmax_t const bytes = std::filesystem::file_size(path, ec);
    if (ec) return std::nullopt;
    std::filesystem::file_time_type const modified = std::filesystem::last_write_time(path, ec);
    if (ec) return std::nullopt;
    return ReplayFileStamp{bytes, modified};
}

/// \brief The path of replay `name` in the panel's directory when `name` passes
///   isReplayFileName and names a regular file there; nullopt otherwise.
std::optional<std::filesystem::path> replayFilePath(ReplayPanel const& panel,
                                                    std::string const& name) {
    if (!isReplayFileName(name)) return std::nullopt;
    std::filesystem::path const path = replaysDirectory(panel) / name;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return std::nullopt;
    return path;
}

/// \brief The whole file at `path`.
/// \throws std::runtime_error when it cannot be opened or read.
std::vector<std::byte> readFileBytes(std::filesystem::path const& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path.filename().string());
    file.seekg(0, std::ios::end);
    std::streamoff const size = file.tellg();
    if (size < 0) throw std::runtime_error("cannot read " + path.filename().string());
    file.seekg(0, std::ios::beg);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty() &&
        !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("cannot read " + path.filename().string());
    }
    return bytes;
}

/// \brief The scan of replay `name` at `path`, from the cache when its stamp is unchanged, else
///   read and scanned now (a failure is cached as its error text, "replay: ..." as scanReplay
///   words it, or the read error).
CachedReplayScan const& cachedScan(ReplayPanel* panel, std::string const& name,
                                   std::filesystem::path const& path) {
    std::optional<ReplayFileStamp> const stamp = stampOf(path);
    auto const found = panel->scans.find(name);
    if (stamp.has_value() && found != panel->scans.end() && found->second.stamp == *stamp) {
        return found->second;
    }
    CachedReplayScan entry;
    entry.stamp = stamp.value_or(ReplayFileStamp{});
    if (!stamp.has_value()) {
        entry.error = "cannot read " + name;
    } else {
        try {
            std::vector<std::byte> const bytes = readFileBytes(path);
            entry.scan = replay::scanReplay(bytes);
        } catch (std::exception const& e) {
            entry.error = e.what();
        }
    }
    CachedReplayScan& slot = panel->scans[name];
    slot = std::move(entry);
    return slot;
}

/// \brief The map file of `stem`, or nullopt when the stem is empty, holds '/', '\\' or "..",
///   or names no regular file.
std::optional<std::string> replayMapPath(ReplayPanel const& panel, std::string const& stem) {
    if (stem.empty() || stem.find('/') != std::string::npos ||
        stem.find('\\') != std::string::npos || stem.find("..") != std::string::npos) {
        return std::nullopt;
    }
    std::string const path = panel.maps_dir.empty()
                                 ? platform::resolveRuntimePath("maps/" + stem + ".fpsmap")
                                 : panel.maps_dir + "/" + stem + ".fpsmap";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return std::nullopt;
    return path;
}

/// \brief `{"ok":false,"error":"map '<stem>' not found"}`.
std::string mapNotFoundJson(std::string const& stem) {
    return overviewFailureJson("map '" + stem + "' not found");
}

/// \brief GET /replays: every replay file of the panel's directory, scanned through the cache
///   (entries of files no longer present are dropped from it), in the header comment's order.
std::string replaysJson(ReplayPanel* panel) {
    std::filesystem::path const dir = replaysDirectory(*panel);
    std::vector<std::string> names;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code type_ec;
        if (!it->is_regular_file(type_ec)) continue;
        std::string const name = it->path().filename().string();
        if (isReplayFileName(name)) names.push_back(name);
    }
    std::erase_if(panel->scans, [&](auto const& entry) {
        return std::find(names.begin(), names.end(), entry.first) == names.end();
    });
    struct Entry {
        std::string name;
        CachedReplayScan const* cached = nullptr;
    };
    std::vector<Entry> entries;
    entries.reserve(names.size());
    for (std::string const& name : names) {
        entries.push_back(Entry{name, &cachedScan(panel, name, dir / name)});
    }
    std::sort(entries.begin(), entries.end(), [](Entry const& a, Entry const& b) {
        bool const a_ok = a.cached->scan.has_value();
        bool const b_ok = b.cached->scan.has_value();
        if (a_ok != b_ok) return a_ok;
        if (a_ok) {
            std::int64_t const a_start = a.cached->scan->header.started_unix_s;
            std::int64_t const b_start = b.cached->scan->header.started_unix_s;
            if (a_start != b_start) return a_start > b_start;
        }
        return a.name < b.name;
    });
    std::ostringstream out;
    out << "{\"ok\":true,\"dir\":" << jsonString(dir.string()) << ",\"replays\":[";
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (i != 0) out << ",";
        Entry const& entry = entries[i];
        out << "{\"file\":" << jsonString(entry.name);
        if (!entry.cached->scan.has_value()) {
            out << ",\"ok\":false,\"error\":" << jsonString(entry.cached->error) << "}";
            continue;
        }
        replay::ReplayScan const& scan = *entry.cached->scan;
        double const duration_s =
            static_cast<double>(toNanos(scan.last_time - scan.first_time)) / 1e9;
        out << ",\"ok\":true,\"map\":" << jsonString(scan.header.map_stem)
            << ",\"role\":" << jsonString(std::string(replay::roleName(scan.header.role)))
            << ",\"fidelity\":"
            << jsonString(std::string(replay::fidelityName(scan.header.fidelity)))
            << ",\"started_unix_s\":" << scan.header.started_unix_s
            << ",\"duration_s\":" << std::fixed << std::setprecision(3) << duration_s
            << std::defaultfloat << ",\"bytes\":" << entry.cached->stamp.bytes
            << ",\"truncated\":" << (scan.truncated ? "true" : "false") << "}";
    }
    out << "]}";
    return out.str();
}

/// \brief POST /replay_terrain: the shading of the map named by replay `body`'s header.
std::string replayTerrainJson(ReplayPanel* panel, std::string const& body) {
    std::string const name = trimmed(body);
    std::optional<std::filesystem::path> const path = replayFilePath(*panel, name);
    if (!path.has_value()) return badReplayNameJson();
    CachedReplayScan const& cached = cachedScan(panel, name, *path);
    if (!cached.scan.has_value()) return overviewFailureJson(cached.error);
    std::string const& stem = cached.scan->header.map_stem;
    std::optional<std::string> const map_path = replayMapPath(*panel, stem);
    if (!map_path.has_value()) return mapNotFoundJson(stem);
    try {
        GameMap const map = loadMap(*map_path);
        return overviewTerrainJson(
            buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells));
    } catch (std::exception const& e) {
        return overviewFailureJson(e.what());
    }
}

/// \brief The open preview for replay `name` at `path`: the kept one when its name and stamp
///   match, else the file decoded, indexed and its map loaded now (replacing the kept one).
/// \throws std::runtime_error with the reason when the file or its map cannot be opened;
///   nothing stays open then.
OpenReplay& openReplay(ReplayPanel* panel, std::string const& name,
                       std::filesystem::path const& path) {
    std::optional<ReplayFileStamp> const stamp = stampOf(path);
    if (panel->open.has_value() && stamp.has_value() && panel->open->file == name &&
        panel->open->stamp == *stamp) {
        return *panel->open;
    }
    panel->open.reset();
    if (!stamp.has_value()) throw std::runtime_error("cannot read " + name);
    auto reader = std::make_unique<replay::ReplayReader>(replay::decodeReplay(readFileBytes(path)));
    std::string const stem = reader->header().map_stem;
    std::optional<std::string> const map_path = replayMapPath(*panel, stem);
    if (!map_path.has_value()) throw std::runtime_error("map '" + stem + "' not found");
    auto map = std::make_unique<GameMap>(loadMap(*map_path));
    panel->open = OpenReplay{name, *stamp, std::move(reader), std::move(map)};
    return *panel->open;
}

/// \brief POST /replay_overview: body "<file> <ms>", split at its last space.
std::string replayOverviewJson(ReplayPanel* panel, std::string const& body) {
    std::string const text = trimmed(body);
    std::size_t const space = text.rfind(' ');
    std::string const name = trimmed(space == std::string::npos ? text : text.substr(0, space));
    std::optional<std::filesystem::path> const path = replayFilePath(*panel, name);
    if (!path.has_value()) return badReplayNameJson();
    if (space == std::string::npos) return overviewFailureJson("bad position");
    std::string const ms_text = trimmed(text.substr(space + 1));
    std::int64_t requested_ms = 0;
    auto const [end, parse_error] =
        std::from_chars(ms_text.data(), ms_text.data() + ms_text.size(), requested_ms);
    if (ms_text.empty() || parse_error != std::errc{} || end != ms_text.data() + ms_text.size()) {
        return overviewFailureJson("bad position");
    }
    try {
        OpenReplay& open = openReplay(panel, name, *path);
        std::int64_t const duration_ms =
            toNanos(open.reader->end() - open.reader->start()) / 1'000'000;
        std::int64_t const position_ms = std::clamp<std::int64_t>(requested_ms, 0, duration_ms);
        NanosecondI64 const at = open.reader->start() + (position_ms * 1'000'000) * ns;
        std::string json = overviewJson(
            buildOverviewFrame(open.reader->worldAt(at), *open.map, open.reader->viewerAt(at)));
        json.pop_back();
        json += ",\"position_ms\":" + std::to_string(position_ms) +
                ",\"duration_ms\":" + std::to_string(duration_ms) + "}";
        return json;
    } catch (std::exception const& e) {
        panel->open.reset();
        return overviewFailureJson(e.what());
    }
}

/// \brief The status line and body a setup or player route answers with.
struct SetupReply {
    char const* status = "200 OK";
    std::string body;
};

/// \brief The 400 "bad setup" reply of a malformed setup request.
SetupReply badSetup() { return {.status = "400 Bad Request", .body = "bad setup\n"}; }

/// \brief The 409 reply while the active player name is protected.
SetupReply noPlayerSelected() { return {.status = "409 Conflict", .body = "no player selected\n"}; }

/// \brief A setup POST body: one `key=value` per line (a trailing '\r' stripped, empty lines
///   skipped); nullopt on a line without '=' or a key outside `allowed_keys`. A repeated key
///   keeps its last value.
std::optional<std::map<std::string, std::string>> parseSetupBody(
    std::string const& body, std::vector<std::string_view> const& allowed_keys) {
    std::map<std::string, std::string> fields;
    std::istringstream lines(body);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::size_t const eq = line.find('=');
        if (eq == std::string::npos) return std::nullopt;
        std::string const key = line.substr(0, eq);
        if (std::ranges::find(allowed_keys, key) == allowed_keys.end()) return std::nullopt;
        fields[key] = line.substr(eq + 1);
    }
    return fields;
}

/// \brief "#RRGGBB" (hex digits of either case) as three channels; nullopt for anything else.
std::optional<std::array<int, 3>> parseSetupColor(std::string const& text) {
    if (text.size() != 7 || text[0] != '#') return std::nullopt;
    std::array<int, 3> rgb{};
    for (std::size_t channel = 0; channel < rgb.size(); ++channel) {
        char const* const begin = text.data() + 1 + (channel * 2);
        auto const [end, error] = std::from_chars(begin, begin + 2, rgb[channel], 16);
        if (error != std::errc{} || end != begin + 2) return std::nullopt;
    }
    return rgb;
}

/// \brief A whole decimal int filling all of `text`; nullopt for empty, partial or overflowing
///   text.
std::optional<int> parseSetupInt(std::string const& text) {
    int value = 0;
    auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

/// \brief The player domain's active name, or nullopt unless it is a known player
///   (`isKnownPlayer`: valid, not protected, its `.player.cfg` present).
/// \todo ISSUE 26-10-12-06 First-start setup leftovers
std::optional<std::string> activePlayerSet(std::string const& config_dir) {
    std::string const name = readActiveSelection(config_dir).at(ConfigSection::k_player);
    if (!isKnownPlayer(config_dir, name)) return std::nullopt;
    return name;
}

/// \brief Writes `domains` of `config` to `config_dir`/<name>.<domain>.cfg; false on the first
///   file that cannot be opened (files written before it stay); false, writing nothing, for the
///   protected name "default".
bool writeSetDomains(std::string const& config_dir, std::string const& name,
                     GameConfig const& config, std::vector<ConfigSection> const& domains) {
    if (isProtectedConfigName(name)) return false;
    std::error_code ec;
    std::filesystem::create_directories(config_dir, ec);
    for (ConfigSection const domain : domains) {
        std::ofstream file(config_dir + "/" + domainFileName(name, domain), std::ios::trunc);
        if (!file) return false;
        file << serializeGameConfigDomain(domain, config);
    }
    return true;
}

/// \brief 200 "saved" when `written`, else 500 "could not write config".
SetupReply savedOrFailed(bool written) {
    if (written) return {.status = "200 OK", .body = "saved\n"};
    return {.status = "500 Internal Server Error", .body = "could not write config\n"};
}

/// \brief POST /setup/player: parses the body and creates the player set.
SetupReply setupPlayer(std::string const& config_dir, std::string const& body) {
    std::optional<std::map<std::string, std::string>> const fields =
        parseSetupBody(body, {"name", "suit", "effect"});
    if (!fields || !fields->contains("name") || !fields->contains("suit") ||
        !fields->contains("effect")) {
        return badSetup();
    }
    std::optional<std::array<int, 3>> const suit = parseSetupColor(fields->at("suit"));
    std::optional<std::array<int, 3>> const effect = parseSetupColor(fields->at("effect"));
    if (!suit || !effect) return badSetup();
    std::optional<std::string> const slug =
        createPlayerSet(config_dir, fields->at("name"), *suit, *effect);
    if (!slug) return badSetup();
    return {.status = "200 OK", .body = *slug + "\n"};
}

/// \brief "low" | "medium" | "high" as a DetailLevel; nullopt for any other token.
std::optional<DetailLevel> detailLevelFromToken(std::string const& token) {
    if (token == "low") return DetailLevel::k_low;
    if (token == "medium") return DetailLevel::k_medium;
    if (token == "high") return DetailLevel::k_high;
    return std::nullopt;
}

/// \brief POST /setup/display: applies the display answers to the active set.
SetupReply setupDisplay(std::string const& config_dir, std::string const& body) {
    std::optional<std::map<std::string, std::string>> const fields =
        parseSetupBody(body, {"width", "height", "window_mode", "detail"});
    if (!fields || fields->size() != 4) return badSetup();
    std::optional<int> const width = parseSetupInt(fields->at("width"));
    std::optional<int> const height = parseSetupInt(fields->at("height"));
    std::optional<WindowMode> const mode = windowModeFromToken(fields->at("window_mode"));
    std::optional<DetailLevel> const detail = detailLevelFromToken(fields->at("detail"));
    if (!width || !height || !mode || !detail) return badSetup();
    if (*width < k_setup_min_width || *width > k_setup_max_width || *height < k_setup_min_height ||
        *height > k_setup_max_height) {
        return {.status = "400 Bad Request", .body = k_setup_display_range_text};
    }
    std::optional<std::string> const name = activePlayerSet(config_dir);
    if (!name) return noPlayerSelected();
    GameConfig const updated = applyDisplaySetup(loadGameConfigNamedSet(config_dir, *name), *width,
                                                 *height, *mode, *detail);
    return savedOrFailed(writeSetDomains(config_dir, *name, updated,
                                         {ConfigSection::k_graphics, ConfigSection::k_hud}));
}

/// \brief POST /setup/keys: applies the key scheme to the active set's input domain.
SetupReply setupKeys(std::string const& config_dir, std::string const& body) {
    std::string const choice = trimmed(body);
    std::optional<KeyScheme> scheme;
    if (choice == "simplified") scheme = KeyScheme::k_simplified;
    if (choice == "advanced") scheme = KeyScheme::k_advanced;
    if (!scheme) return badSetup();
    std::optional<std::string> const name = activePlayerSet(config_dir);
    if (!name) return noPlayerSelected();
    GameConfig const defaults =
        loadGameConfigNamedSet(config_dir, std::string(k_protected_config_name));
    GameConfig const updated =
        applyKeyScheme(loadGameConfigNamedSet(config_dir, *name), defaults, *scheme);
    return savedOrFailed(writeSetDomains(config_dir, *name, updated, {ConfigSection::k_input}));
}

/// \brief POST /setup/finish "skip": tutorial_completed = 1 in the active set's player domain.
SetupReply setupSkipTutorial(std::string const& config_dir, std::string const& name) {
    GameConfig updated = loadGameConfigNamedSet(config_dir, name);
    updated.tutorial_completed = 1;
    return savedOrFailed(writeSetDomains(config_dir, name, updated, {ConfigSection::k_player}));
}

/// \brief Three 0..255 channels as upper-case "#RRGGBB".
std::string hexColor(std::array<int, 3> const& rgb) {
    std::ostringstream out;
    out << '#' << std::uppercase << std::hex << std::setfill('0');
    for (int const channel : rgb) out << std::setw(2) << channel;
    return out.str();
}

/// \brief GET /players: the active slug (or null) and every listPlayers entry as JSON.
std::string playersJson(std::string const& config_dir) {
    std::optional<std::string> const active = activePlayerSet(config_dir);
    std::ostringstream out;
    out << "{\"active\":" << (active ? jsonString(*active) : std::string("null"))
        << ",\"players\":[";
    bool first = true;
    for (PlayerEntry const& player : listPlayers(config_dir)) {
        if (!first) out << ",";
        first = false;
        out << "{\"config\":" << jsonString(player.config_name)
            << ",\"name\":" << jsonString(player.player_name)
            << ",\"color\":" << jsonString(hexColor(player.suit_rgb))
            << ",\"effect\":" << jsonString(hexColor(player.effect_rgb)) << "}";
    }
    out << "]}";
    return out.str();
}

/// \brief The model viewer's memory across requests: the last PNG and the render count.
struct ModelViewState {
    std::string png_path;
    int renders = 0;
};

/// \brief One POST /model_view answer.
struct ModelViewReply {
    char const* status = "200 OK";
    char const* content_type = "application/json";
    std::string body;
};

/// \brief Answers POST /model_view with `body` (see the endpoint table in the header).
/// \detail Parses first, so a bad spec answers 400 whether or not a renderer exists.
ModelViewReply postModelView(ModelViewState* state,
                             std::function<ModelRenderResult(ModelShotSpec const&)> const& render,
                             std::string const& body) {
    std::variant<ModelShotSpec, std::string> const parsed = parseModelShotText(body);
    if (std::string const* error = std::get_if<std::string>(&parsed)) {
        return {"400 Bad Request", "text/plain", *error + "\n"};
    }
    if (!render) {
        return {"503 Service Unavailable", "application/json",
                "{\"error\":\"model viewer unavailable\"}"};
    }
    ModelRenderResult const result = render(std::get<ModelShotSpec>(parsed));
    if (!result.ok) {
        return {"500 Internal Server Error", "application/json",
                "{\"error\":" + jsonString(result.message) + "}"};
    }
    state->png_path = result.png_path;
    ++state->renders;
    return {"200 OK", "application/json",
            "{\"image\":\"/model_view.png?v=" + std::to_string(state->renders) + "\"}"};
}

/// \brief The remembered PNG's bytes, nullopt before the first render or when unreadable.
std::optional<std::string> readModelViewPng(ModelViewState const& state) {
    if (state.png_path.empty()) return std::nullopt;
    std::ifstream in(state.png_path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream bytes;
    bytes << in.rdbuf();
    return bytes.str();
}

}  // namespace

bool isReplayFileName(std::string_view name) {
    constexpr std::string_view k_suffix = ".ubreplay";
    if (name.size() <= k_suffix.size() || !name.ends_with(k_suffix)) return false;
    return name.find('/') == std::string_view::npos && name.find('\\') == std::string_view::npos &&
           name.find("..") == std::string_view::npos;
}

ConfigServer::ConfigServer(std::uint16_t port) {
    platform::initSockets();
    m_listen_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (!platform::isValidSocket(m_listen_fd)) fail("socket");
    int const on = 1;
    ::setsockopt(m_listen_fd, SOL_SOCKET, SO_REUSEADDR, platform::sendBuffer(&on),
                 static_cast<platform::SocketLen>(sizeof(on)));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // a LOCAL control panel, loopback only
    addr.sin_port = htons(port);
    if (::bind(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) fail("bind");
    if (::listen(m_listen_fd, 4) < 0) fail("listen");
}

ConfigServer::~ConfigServer() { platform::closeSocket(m_listen_fd); }

std::uint16_t ConfigServer::port() const {
    sockaddr_in addr{};
    platform::SocketLen len = sizeof(addr);
    if (::getsockname(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), &len) < 0)
        fail("getsockname");
    return ntohs(addr.sin_port);
}

void ConfigServer::servePanel(std::string const& config_dir,
                              std::function<std::string(StartAction const&)> launch,
                              std::string const& replays_dir, std::string const& maps_dir,
                              std::function<ModelRenderResult(ModelShotSpec const&)> render_model) {
    ModelViewState model_view;
    ReplayPanel replay_panel;
    replay_panel.replays_dir = replays_dir;
    replay_panel.maps_dir = maps_dir;
    while (true) {
        platform::SocketHandle const fd = ::accept(m_listen_fd, nullptr, nullptr);
        if (!platform::isValidSocket(fd)) {
            if (platform::lastSocketError() == platform::SocketError::k_interrupted) continue;
            return;  // listen socket broke
        }
        // A stuck client must not hang the panel: bounded per-request time.
        (void)platform::setReceiveTimeout(fd, std::chrono::seconds(2));

        Request request;
        if (!readRequest(fd, &request)) {
            platform::closeSocket(fd);
            continue;
        }
        std::string domain_name;
        std::string config_name;
        std::string crosshair_name;
        if (request.method == "GET" && request.target == "/") {
            respond(fd, "200 OK", "text/html", pageHtml());
        } else if (request.method == "GET" && request.target == "/info") {
            respond(fd, "200 OK", "text/html; charset=utf-8", k_info_page_html);
        } else if (request.method == "GET" && request.target == "/config") {
            respond(fd, "200 OK", "text/plain", mergedConfigText(config_dir));
        } else if (request.method == "GET" && request.target == "/schema") {
            respond(fd, "200 OK", "application/json", configSchemaJson());
        } else if (request.method == "GET" && request.target == "/configs") {
            respond(fd, "200 OK", "application/json", configsJson(config_dir));
        } else if (request.method == "GET" && request.target == "/crosshairs") {
            respond(fd, "200 OK", "application/json", crosshairsJson(config_dir));
        } else if (request.method == "GET" && request.target == "/crosshair_selectors") {
            respond(fd, "200 OK", "application/json", crosshairSelectorsJson());
        } else if (request.method == "GET" && request.target == "/loadout_tables") {
            respond(fd, "200 OK", "application/json", loadoutTablesJson());
        } else if (request.method == "GET" && request.target == "/configs/active") {
            respond(fd, "200 OK", "application/json", activeSelectionJson(config_dir));
        } else if (request.method == "POST" && request.target == "/configs/active") {
            writeActiveSelection(config_dir, parseActiveSelectionText(request.body));
            respond(fd, "200 OK", "text/plain", "saved active selection\n");
        } else if (request.method == "POST" && request.target == "/config") {
            // Replaces all six ACTIVE domain files at once (a merged-view
            // convenience write): parsed once as the full-format blob, then
            // re-split and written per domain so each domain file only ever
            // holds its own keys.
            std::vector<std::string> warnings;
            GameConfig const parsed = parseGameConfig(request.body, &warnings);
            std::map<ConfigSection, std::string> const selection = readActiveSelection(config_dir);
            GameConfig default_config =
                loadGameConfigNamedSet(config_dir, std::string(k_protected_config_name));
            default_config.player_uid = parsed.player_uid;
            std::string changed_protected;
            for (ConfigSection const domain : allConfigSections()) {
                if (!isProtectedConfigName(selection.at(domain))) continue;
                if (!domainDiffers(domain, parsed, default_config)) continue;
                if (!changed_protected.empty()) changed_protected += ", ";
                changed_protected += configSectionName(domain);
            }
            if (!changed_protected.empty()) {
                respond(fd, "409 Conflict", "text/plain",
                        "default is read-only: " + changed_protected +
                            " changed; save under another name\n");
                platform::closeSocket(fd);
                continue;
            }
            std::error_code ec;
            std::filesystem::create_directories(config_dir, ec);
            std::string report;
            bool write_failed = false;
            for (ConfigSection const domain : allConfigSections()) {
                std::string const name = selection.at(domain);
                if (isProtectedConfigName(name)) continue;
                std::string const path = config_dir + "/" + domainFileName(name, domain);
                std::ofstream file(path, std::ios::trunc);
                if (!file) {
                    write_failed = true;
                    report += "could not write " + path + "\n";
                    continue;
                }
                file << serializeGameConfigDomain(domain, parsed);
            }
            if (write_failed) {
                respond(fd, "500 Internal Server Error", "text/plain", report);
            } else {
                report = "saved " + config_dir + "\n" + report;
                for (std::string const& warning : warnings) report += warning + "\n";
                report += hudLayoutReport(parsed);
                respond(fd, "200 OK", "text/plain", report);
            }
        } else if ((request.method == "GET" || request.method == "POST") &&
                   parseConfigsPath(request.target, &domain_name, &config_name)) {
            std::optional<ConfigSection> const domain = configSectionFromName(domain_name);
            if (!isValidConfigName(config_name) || !domain.has_value()) {
                respond(fd, "404 Not Found", "text/plain", "unknown config\n");
            } else if (request.method == "POST" && isProtectedConfigName(config_name)) {
                respond(fd, "403 Forbidden", "text/plain",
                        "default is read-only; save under another name\n");
            } else if (request.method == "GET") {
                std::string const path = config_dir + "/" + domainFileName(config_name, *domain);
                std::ifstream file(path);
                if (!file) {
                    respond(fd, "404 Not Found", "text/plain", "not found: " + path);
                } else {
                    std::ostringstream contents;
                    contents << file.rdbuf();
                    respond(fd, "200 OK", "text/plain", contents.str());
                }
            } else {  // POST: validate through the domain-scoped parser first
                DomainParseResult const result = parseGameConfigDomain(*domain, request.body);
                if (!result.errors.empty()) {
                    std::string report;
                    for (std::string const& error : result.errors) report += error + "\n";
                    respond(fd, "400 Bad Request", "text/plain", report);
                } else {
                    std::error_code ec;
                    std::filesystem::create_directories(config_dir, ec);
                    std::string const path =
                        config_dir + "/" + domainFileName(config_name, *domain);
                    std::ofstream file(path, std::ios::trunc);
                    if (!file) {
                        respond(fd, "500 Internal Server Error", "text/plain",
                                "could not write " + path);
                    } else {
                        file << request.body;
                        std::string report = "saved " + path + "\n";
                        for (std::string const& warning : result.warnings) report += warning + "\n";
                        if (*domain == ConfigSection::k_hud)
                            report += hudLayoutReport(result.config);
                        respond(fd, "200 OK", "text/plain", report);
                    }
                }
            }
        } else if ((request.method == "GET" || request.method == "POST") &&
                   parseCrosshairsPath(request.target, &crosshair_name)) {
            if (!isValidConfigName(crosshair_name)) {
                respond(fd, "404 Not Found", "text/plain", "unknown crosshair\n");
            } else if (request.method == "POST" && isProtectedConfigName(crosshair_name)) {
                respond(fd, "403 Forbidden", "text/plain",
                        "default is read-only; save under another name\n");
            } else if (request.method == "GET") {
                std::string const path = config_dir + "/" + crosshairFileName(crosshair_name);
                std::ifstream file(path);
                if (!file) {
                    respond(fd, "404 Not Found", "text/plain", "not found: " + path);
                } else {
                    std::ostringstream contents;
                    contents << file.rdbuf();
                    respond(fd, "200 OK", "text/plain", contents.str());
                }
            } else {  // POST: written verbatim regardless of parse errors, like a hud_element line
                std::error_code ec;
                std::filesystem::create_directories(config_dir, ec);
                std::string const path = config_dir + "/" + crosshairFileName(crosshair_name);
                std::ofstream file(path, std::ios::trunc);
                if (!file) {
                    respond(fd, "500 Internal Server Error", "text/plain",
                            "could not write " + path);
                } else {
                    file << request.body;
                    render::CrosshairSet const parsed = render::parseCrosshairFile(request.body);
                    std::string report = "saved " + path + "\n";
                    for (render::HudParseError const& error : parsed.errors) {
                        report += "line " + std::to_string(error.line_index + 1) + ": " +
                                  error.message + "\n";
                    }
                    respond(fd, "200 OK", "text/plain", report);
                }
            }
        } else if (request.method == "GET" && request.target == "/setup") {
            respond(fd, "200 OK", "application/json",
                    firstStartNeeded(config_dir) ? "{\"needed\":true}" : "{\"needed\":false}");
        } else if (request.method == "GET" && request.target == "/players") {
            respond(fd, "200 OK", "application/json", playersJson(config_dir));
        } else if (request.method == "POST" && request.target == "/setup/player") {
            SetupReply const reply = setupPlayer(config_dir, request.body);
            respond(fd, reply.status, "text/plain", reply.body);
        } else if (request.method == "POST" && request.target == "/setup/display") {
            SetupReply const reply = setupDisplay(config_dir, request.body);
            respond(fd, reply.status, "text/plain", reply.body);
        } else if (request.method == "POST" && request.target == "/setup/keys") {
            SetupReply const reply = setupKeys(config_dir, request.body);
            respond(fd, reply.status, "text/plain", reply.body);
        } else if (request.method == "POST" && request.target == "/setup/finish") {
            std::string const choice = trimmed(request.body);
            std::optional<std::string> const name = activePlayerSet(config_dir);
            if (choice != "tutorial" && choice != "skip") {
                SetupReply const reply = badSetup();
                respond(fd, reply.status, "text/plain", reply.body);
            } else if (!name) {
                SetupReply const reply = noPlayerSelected();
                respond(fd, reply.status, "text/plain", reply.body);
            } else if (choice == "tutorial") {
                StartAction const action{StartAction::Mode::k_tutorial, {}, {}};
                respond(fd, "200 OK", "text/plain", launch(action) + "\n");
            } else {
                SetupReply const reply = setupSkipTutorial(config_dir, *name);
                respond(fd, reply.status, "text/plain", reply.body);
            }
        } else if (request.method == "POST" && request.target == "/players/select") {
            std::string const slug = trimmed(request.body);
            if (!isKnownPlayer(config_dir, slug)) {
                respond(fd, "404 Not Found", "text/plain", "unknown player\n");
            } else if (selectPlayer(config_dir, slug)) {
                respond(fd, "200 OK", "text/plain", "selected " + slug + "\n");
            } else {
                respond(fd, "500 Internal Server Error", "text/plain", "could not write config\n");
            }
        } else if (request.method == "POST" && request.target == "/query") {
            GameConfig const config = parseGameConfig(mergedConfigText(config_dir));
            respond(fd, "200 OK", "text/plain", queryGameServer(request.body, config.net_port));
        } else if (request.method == "POST" && request.target == "/overview") {
            GameConfig const config = parseGameConfig(mergedConfigText(config_dir));
            respond(fd, "200 OK", "application/json", queryOverview(request.body, config.net_port));
        } else if (request.method == "POST" && request.target == "/overview_terrain") {
            GameConfig const config = parseGameConfig(mergedConfigText(config_dir));
            respond(fd, "200 OK", "application/json",
                    queryOverviewTerrain(request.body, config.net_port));
        } else if (request.method == "GET" && request.target == "/replays") {
            respond(fd, "200 OK", "application/json", replaysJson(&replay_panel));
        } else if (request.method == "POST" && request.target == "/replay_terrain") {
            respond(fd, "200 OK", "application/json",
                    replayTerrainJson(&replay_panel, request.body));
        } else if (request.method == "POST" && request.target == "/replay_overview") {
            respond(fd, "200 OK", "application/json",
                    replayOverviewJson(&replay_panel, request.body));
        } else if (request.method == "POST" && request.target == "/model_view") {
            ModelViewReply const reply = postModelView(&model_view, render_model, request.body);
            respond(fd, reply.status, reply.content_type, reply.body);
        } else if (request.method == "GET" && (request.target == "/model_view.png" ||
                                               request.target.starts_with("/model_view.png?"))) {
            std::optional<std::string> const png = readModelViewPng(model_view);
            if (png) {
                respond(fd, "200 OK", "image/png", *png);
            } else {
                respond(fd, "404 Not Found", "text/plain", "no model view\n");
            }
        } else if (request.method == "POST" && request.target == "/start") {
            if (trimmed(request.body) == "quit") {
                respond(fd, "200 OK", "text/plain", "panel closed\n");
                platform::closeSocket(fd);
                return;
            }
            std::optional<StartAction> const action = parseStartAction(request.body);
            if (!action) {
                respond(fd, "400 Bad Request", "text/plain", "unknown start action\n");
            } else if (action->mode == StartAction::Mode::k_replay &&
                       !replayFilePath(replay_panel, action->replay_file).has_value()) {
                respond(fd, "400 Bad Request", "text/plain", "bad replay name\n");
            } else {
                // Launch and KEEP SERVING -- the panel is a launcher, not a
                // one-shot gate.
                respond(fd, "200 OK", "text/plain", launch(*action) + "\n");
            }
        } else {
            respond(fd, "404 Not Found", "text/plain", "unknown endpoint\n");
        }
        platform::closeSocket(fd);
    }
}

}  // namespace unbound
