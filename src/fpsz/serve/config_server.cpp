#include "src/fpsz/serve/config_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

#include "src/fpsz/config/game_config.hpp"
#include "src/fpsz/net/messages.hpp"
#include "src/fpsz/net/udp_channel.hpp"

namespace fpsz {

namespace {

constexpr std::size_t k_max_request_bytes = 128 * 1024;  // config text is tiny; be generous

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string("ConfigServer: ") + what + ": " + std::strerror(errno));
}

// The whole UI: tabs over the same `key = value` config text. Section tabs
// list their keys explicitly; keys the page doesn't know yet fall into the
// settings tab automatically, so config growth never loses fields. Bindings
// capture real key/mouse presses (KeyboardEvent.code -> SDL scancode name).
char const* k_page = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><title>fpsz</title>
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
label { flex:0 0 11em; color:#9ab; }
input, select { background:#20202e; color:#dde; border:1px solid #445;
        padding:0.3em 0.5em; font-family:monospace; }
.row input { flex:1; }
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
</style></head>
<body>
<h1>fpsz</h1>
<nav>
<button data-tab="player">player</button>
<button data-tab="settings">settings</button>
<button data-tab="hud">hud</button>
<button data-tab="bindings">key bindings</button>
<button data-tab="loadouts">loadouts</button>
<button data-tab="play">play</button>
<button data-tab="serve">serve</button>
</nav>

<div class="tab" id="tab-player"><div id="form-player"></div></div>
<div class="tab" id="tab-settings"><div id="form-settings"></div></div>
<div class="tab" id="tab-hud">
<p class="dim">HUD layout customization is coming. It will use a small layout
language per element (health bar, energy, speed gauge, weapon panel):</p>
<p class="dim">&nbsp;&nbsp;anchor: top | bottom | left | right | center,
each +/- N pixels;<br>&nbsp;&nbsp;size: width / height N pixels;
orientation: horizontal | vertical;<br>&nbsp;&nbsp;plus per-element on/off.</p>
<p class="dim">Later: drag &amp; drop on a live preview.</p>
</div>
<div class="tab" id="tab-bindings">
<p class="dim">Click a field, then press the key or mouse button
(Esc cancels, Backspace clears).</p>
<div id="form-bindings"></div>
</div>
<div class="tab" id="tab-loadouts">
<p class="dim">Loadouts are coming: 10 slots, each choosing a suit
(light/medium/heavy) and a weapon per weapon slot, with live suit/weapon
stats pulled from the game's own data tables (one source of truth, no
duplicated numbers).</p>
</div>
<div class="tab" id="tab-play">
<div class="row"><label>server address</label><input id="play-address" placeholder="192.168.0.10 or ip:port"></div>
<div class="row"><label></label><button class="small" onclick="queryServer()">query</button></div>
<pre id="play-info" class="dim">enter an address and query it.</pre>
<button class="action" onclick="start('local')">Play local</button>
<button class="action" onclick="start('host')">Host &amp; play</button>
<button class="action" onclick="startConnect()">Connect</button>
</div>
<div class="tab" id="tab-serve">
<div id="form-serve"></div>
<p class="dim">Runs the dedicated headless server (no window, no local player)
with the map from the settings tab. Terminate it from the terminal.</p>
<button class="action" onclick="start('serve')">Run dedicated server</button>
</div>

<button class="action" onclick="save()">Save</button>
<button class="small" onclick="quitPanel()">quit panel</button>
<pre id="status"></pre>

<script>
const tabKeys = {
  player: ['player_name', 'player_color', 'effect_color'],
  serve: ['server_name', 'net_port', 'max_players'],
};
const bindPrefix = 'bind_';
let values = {};   // key -> value (bindings kept as raw "a, b" text)
let keyOrder = [];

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

function makeRow(parent, key, value) {
  const row = document.createElement('div');
  row.className = 'row';
  const label = document.createElement('label');
  label.textContent = key;
  row.append(label);
  const input = document.createElement('input');
  input.id = 'k_' + key;
  if (key === 'player_color' || key === 'effect_color') input.type = 'color';
  input.value = value;
  input.oninput = () => { values[key] = input.value; };
  row.append(input);
  parent.append(row);
}

function makeBindRow(parent, key, value) {
  const row = document.createElement('div');
  row.className = 'row';
  const label = document.createElement('label');
  label.textContent = key.slice(bindPrefix.length);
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
      window.addEventListener('keydown', onKey, true);
      field.addEventListener('mousedown', onMouse, true);
    };
    row.append(field);
  }
  parent.append(row);
}

async function load() {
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
  const formPlayer = document.getElementById('form-player');
  const formSettings = document.getElementById('form-settings');
  const formServe = document.getElementById('form-serve');
  const formBindings = document.getElementById('form-bindings');
  for (const el of [formPlayer, formSettings, formServe, formBindings]) el.innerHTML = '';
  for (const key of keyOrder) {
    if (key.startsWith(bindPrefix)) makeBindRow(formBindings, key, values[key]);
    else if (tabKeys.player.includes(key)) makeRow(formPlayer, key, values[key]);
    else if (tabKeys.serve.includes(key)) makeRow(formServe, key, values[key]);
    else makeRow(formSettings, key, values[key]);  // everything else, incl. future keys
  }
}
function serialize() {
  return keyOrder.map(k => k + ' = ' + (values[k] || '')).join('\n') + '\n';
}
async function save() {
  const r = await fetch('/config', { method: 'POST', body: serialize() });
  document.getElementById('status').textContent = await r.text();
}
async function queryServer() {
  const address = document.getElementById('play-address').value.trim();
  const info = document.getElementById('play-info');
  if (address.length === 0) { info.textContent = 'enter an address first.'; return; }
  info.textContent = 'querying ' + address + ' ...';
  const r = await fetch('/query', { method: 'POST', body: address });
  info.textContent = await r.text();
}
async function start(mode) {
  // The panel stays alive: every action launches an independent game/server
  // process, so one browser window can start a server and join it N times.
  await save();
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
  };
}
document.querySelector('nav button').click();
load();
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
bool readRequest(int fd, Request* out) {
    std::string data;
    std::size_t header_end = std::string::npos;
    char buf[4096];
    while (true) {
        header_end = data.find("\r\n\r\n");
        if (header_end != std::string::npos) break;
        ssize_t const n = ::recv(fd, buf, sizeof(buf), 0);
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
        ssize_t const n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        data.append(buf, static_cast<std::size_t>(n));
        if (data.size() > k_max_request_bytes) return false;
    }
    out->body = data.substr(body_start, content_length);
    return true;
}

void respond(int fd, char const* status, char const* content_type, std::string const& body) {
    std::ostringstream out;
    out << "HTTP/1.1 " << status << "\r\nContent-Type: " << content_type
        << "\r\nContent-Length: " << body.size() << "\r\nConnection: close\r\n\r\n"
        << body;
    std::string const text = out.str();
    (void)::send(fd, text.data(), text.size(), MSG_NOSIGNAL);
}

std::string configTextFor(std::string const& config_path) {
    std::ifstream file(config_path);
    if (!file) return serializeGameConfig(GameConfig{});
    std::ostringstream contents;
    contents << file.rdbuf();
    return contents.str();
}

std::string trimmed(std::string const& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) --end;
    return s.substr(begin, end - begin);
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
            for (std::vector<std::byte> const& datagram : channel.receive()) {
                try {
                    if (messageType(datagram) != MessageType::k_server_info) continue;
                    ServerInfoData const info = decodeServerInfo(datagram);
                    std::ostringstream out;
                    out << "online: " << info.server_name << "\nmap: " << info.map_name
                        << "\nplayers: " << static_cast<int>(info.player_count) << "/"
                        << static_cast<int>(info.max_players) << "\n";
                    return out.str();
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

std::optional<StartAction> parseStartAction(std::string const& body) {
    std::string const text = trimmed(body);
    if (text == "local") return StartAction{StartAction::Mode::k_local, {}};
    if (text == "host") return StartAction{StartAction::Mode::k_host, {}};
    if (text == "serve") return StartAction{StartAction::Mode::k_serve, {}};
    if (text.rfind("connect ", 0) == 0) {
        std::string const address = trimmed(text.substr(std::strlen("connect ")));
        if (address.empty()) return std::nullopt;
        return StartAction{StartAction::Mode::k_connect, address};
    }
    return std::nullopt;
}

}  // namespace

ConfigServer::ConfigServer(std::uint16_t port) {
    m_listen_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (m_listen_fd < 0) fail("socket");
    int const on = 1;
    ::setsockopt(m_listen_fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // a LOCAL control panel, loopback only
    addr.sin_port = htons(port);
    if (::bind(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) fail("bind");
    if (::listen(m_listen_fd, 4) < 0) fail("listen");
}

ConfigServer::~ConfigServer() {
    if (m_listen_fd >= 0) ::close(m_listen_fd);
}

std::uint16_t ConfigServer::port() const {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (::getsockname(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), &len) < 0)
        fail("getsockname");
    return ntohs(addr.sin_port);
}

void ConfigServer::servePanel(std::string const& config_path,
                              std::function<std::string(StartAction const&)> launch) {
    while (true) {
        int const fd = ::accept(m_listen_fd, nullptr, nullptr);
        if (fd < 0) {
            if (errno == EINTR) continue;
            return;  // listen socket broke
        }
        // A stuck client must not hang the panel: bounded per-request time.
        timeval timeout{2, 0};
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        Request request;
        if (!readRequest(fd, &request)) {
            ::close(fd);
            continue;
        }
        if (request.method == "GET" && request.target == "/") {
            respond(fd, "200 OK", "text/html", k_page);
        } else if (request.method == "GET" && request.target == "/config") {
            respond(fd, "200 OK", "text/plain", configTextFor(config_path));
        } else if (request.method == "POST" && request.target == "/config") {
            // Parse first so typos are reported immediately; the file is the
            // user's text either way (bad values warn-and-default at load).
            std::vector<std::string> warnings;
            (void)parseGameConfig(request.body, &warnings);
            std::ofstream file(config_path, std::ios::trunc);
            if (!file) {
                respond(fd, "500 Internal Server Error", "text/plain",
                        "could not write " + config_path);
            } else {
                file << request.body;
                std::string report = "saved " + config_path + "\n";
                for (std::string const& warning : warnings) report += warning + "\n";
                respond(fd, "200 OK", "text/plain", report);
            }
        } else if (request.method == "POST" && request.target == "/query") {
            GameConfig const config = parseGameConfig(configTextFor(config_path));
            respond(fd, "200 OK", "text/plain", queryGameServer(request.body, config.net_port));
        } else if (request.method == "POST" && request.target == "/start") {
            if (trimmed(request.body) == "quit") {
                respond(fd, "200 OK", "text/plain", "panel closed\n");
                ::close(fd);
                return;
            }
            std::optional<StartAction> const action = parseStartAction(request.body);
            if (!action) {
                respond(fd, "400 Bad Request", "text/plain", "unknown start action\n");
            } else {
                // Launch and KEEP SERVING -- the panel is a launcher, not a
                // one-shot gate.
                respond(fd, "200 OK", "text/plain", launch(*action) + "\n");
            }
        } else {
            respond(fd, "404 Not Found", "text/plain", "unknown endpoint\n");
        }
        ::close(fd);
    }
}

}  // namespace fpsz
