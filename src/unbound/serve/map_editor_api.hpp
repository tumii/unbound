/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/platform/logged_child.hpp"

// Everything the browser map editor asks the configure server for, without a socket: the editor's
// own files, the map sources (list, open, save in place) and the bake.
namespace unbound {

/// \brief The largest body a map save may have, about 16 times the largest map source.
inline constexpr std::size_t k_max_map_save_bytes = std::size_t{64} * 1024 * 1024;

/// \brief Where the map editor finds its sources and how it bakes them.
struct MapEditorSetup {
    std::string maps_dir;     ///< Holds `<n>_source/`; a bake by map_compile writes `<n>.map.ubd`
                              ///< here.
    std::string map_compile;  ///< The map_compile program; empty = bake with
                              ///< `bazel build //maps:<n>`.
    std::string bake_log;     ///< The file a bake's output goes to, replaced by every bake.
};

/// \brief The setup for a panel started in `working_dir`.
/// \detail When `<working_dir>/MODULE.bazel` is a file and `<working_dir>/maps` a directory (a
///   repo checkout): maps_dir = `<working_dir>/maps`, map_compile empty. Otherwise maps_dir =
///   `runtime_maps_dir` and map_compile = `<exe_dir>/map_compile` (`.exe` on Windows), whether or
///   not that file exists. bake_log is copied through. A '/' is always added between
///   folder and name, also after a folder that already ends in one ("x/" gives "x//maps").
/// \pre In a repo checkout, `working_dir` is this process's working directory (bazel runs there).
[[nodiscard]] MapEditorSetup defaultMapEditorSetup(std::string const& working_dir,
                                                   std::string const& runtime_maps_dir,
                                                   std::string const& exe_dir,
                                                   std::string const& bake_log);

/// \brief A program and its arguments.
struct BakeCommand {
    std::string exe;                ///< A path, or a bare name to search for.
    std::vector<std::string> args;  ///< argv[1..].
};

/// \brief The command that bakes map `name`. Pure.
/// \pre `name` matches [a-z0-9_]+.
/// \detail With an empty map_compile: `bazel` with {"build", "//maps:<name>"}. Otherwise that
///   program with {"<maps_dir>/<name>_source/<manifest>", "<maps_dir>/<name>.map.ubd"}.
[[nodiscard]] BakeCommand bakeCommand(MapEditorSetup const& setup, std::string const& name,
                                      std::string const& manifest);

/// \brief One HTTP answer.
struct EditorReply {
    char const* status;        ///< Code and reason, e.g. "404 Not Found".
    char const* content_type;  ///< The Content-Type header's value.
    std::string body;          ///< May hold any bytes.
};

/// \brief The map editor's HTTP endpoints without a socket.
/// \detail A `?query` is ignored; targets are not percent-decoded. `<n>` must match `[a-z0-9_]+`;
///   any other name is 404. Every error body is `{"error":"<text>"}`. Every JSON answer has
///   content type `application/json`.
///
///   - `GET /editor/`: 200, `index.html` as `text/html; charset=utf-8`.
///   - `GET /editor/<file>`: 200, that embedded file; `.js` as `text/javascript; charset=utf-8`,
///     else as `text/html; charset=utf-8`. Unknown file: 404.
///   - `GET /editor/api/maps`: 200 `{"maps":["<n>",...]}`, sorted by name.
///   - `GET /editor/api/maps/<n>`: 200, the source folder as frames, `application/octet-stream`.
///     No such source: 404. A file that cannot be read: 500.
///   - `PUT /editor/api/maps/<n>`, body = frames: 200
///     `{"written":<count>,"dir":"maps/<n>_source"}`. Refused: 400. Disk error: 500.
///   - `GET /editor/api/bake`: 200 with one of `{"state":"idle"}`,
///     `{"state":"running","name":"<n>"}` and
///     `{"state":"done","name":"<n>","exitCode":<int>,"tail":"<text>"}`.
///   - `POST /editor/api/bake/<n>`: 202 `{"name":"<n>"}`. Checked in this order: no such source:
///     404, also while another bake runs; a bake running: 409; the program did not start: 500.
///   - A known path with another method: 405.
///   - Any other path under `/editor/`: 404.
///
///   A known path is one of the entries above with a valid `<n>` (the map need not exist) or the
///   name of an embedded file.
///
///   Other origins: no answer carries an `Access-Control-*` header and `OPTIONS` is 405.
///   This class checks neither `Host` nor `Origin`: its caller must refuse foreign requests before
///   it calls handle(), as `ConfigServer::servePanel` does (`isOwnPanelRequest`).
///
///   Map source: a directory `<maps_dir>/<n>_source` with exactly one regular file `*.json` at its
///   root besides `editor.json`, its manifest (of any name). Folders that are not one, or whose
///   `<n>` is not a valid name, are left out of the list and are 404 to open or bake. A missing
///   maps_dir lists no maps. Every request reads the disk anew.
///
///   Frames (both directions): for each file, `<byte count in decimal> <name>\n` followed by
///   exactly that many bytes, then the next file. Nothing comes before, between or after. An empty
///   body is zero files. The count is digits only; the name is everything after the first space, so
///   it may hold spaces. Names are relative with `/` separators. An opened source is sent sorted by
///   name (byte order): every regular file of the folder and its subfolders except those under a
///   `__pycache__` folder. A name that is not UTF-8 is sent as its bytes; the browser reads each
///   invalid byte sequence as U+FFFD, so a save writes such a file a second time under the
///   changed name and leaves the old one.
///
///   Save: checks everything before it writes anything. It refuses (400, nothing written or
///   created) a malformed frame, a repeated name, an unsafe name, and a set of files that does not
///   have `<n>.json` as its one `*.json` at the root besides `editor.json`. So a map
///   named `editor` can never be saved: `editor.json` is not a manifest. It also refuses a folder
///   that already has, at its root, a regular `*.json` file other than `editor.json` and
///   `<n>.json` (the saved map would leave the list), even beside `<n>.json`; the error names the
///   first such file by name. A folder that does not exist passes that check, one that exists and
///   cannot be listed is a disk error (500). It refuses a name that is also a folder of another
///   name of the request, at any depth (`a` with `a/b`, `a/b` with `a/b/c`; not `a.b` or `ab`
///   with `a/b`). An unsafe name is
///   empty, longer than 255 bytes, has an empty, `.` or `..` component (so a leading, trailing or
///   doubled `/` too), or contains `\`, `:` or a byte below 0x20. It then creates the folder and
///   subfolders as needed, writes each file to `<file>.unbound-tmp` and renames it over the target,
///   which keeps an existing target's permissions. Files the request does not name stay. A disk
///   error (500) ends the save: the file it struck keeps its old content and leaves no
///   `.unbound-tmp`, files already replaced stay replaced. A last component the file system cannot
///   hold with the `.unbound-tmp` suffix added (on most, one above 243 bytes) is such an error.
///
///   Bake: starts bakeCommand() through platform::spawnLogged and never waits; `GET
///   /editor/api/bake` polls it. One bake runs at a time, whatever its map. `exitCode` is the
///   child's exit code, -1 when its exit status could not be read. `tail` is the last 20 lines of
///   the log, read from at most its last 64 KiB, `\r` removed, joined by `\n`, without a trailing
///   newline; blank lines at the log's end are dropped before the 20 are counted, those between
///   other lines count. It is "" for an empty or unreadable log. It is read once, by the first
///   request that finds the child exited. A finished job stays "done" until the next one starts; a
///   bake that did not start (500) changes nothing. Destroying the object leaves a running bake to
///   finish on its own.
///
///   Not thread-safe; owns at most one bake child.
class MapEditorApi {
   public:
    /// \brief Serves the maps of `setup`. Touches neither disk nor processes.
    /// \pre As platform::spawnLogged: on POSIX, spawnSelf has not been called in this process.
    explicit MapEditorApi(MapEditorSetup setup);

    /// \brief Answers one request, as the class detail lays out.
    /// \detail `body` is read by a save only.
    /// \pre isMapEditorTarget(target).
    [[nodiscard]] EditorReply handle(std::string_view method, std::string_view target,
                                     std::string const& body);

   private:
    /// \brief How a finished bake ended.
    struct BakeResult {
        int exit_code;
        std::string tail;
    };

    /// \brief Records the bake child's result and releases it once it has exited.
    void pollBake();
    /// \brief The answer to GET /editor/api/bake.
    [[nodiscard]] EditorReply bakeStatus();
    /// \brief The answer to POST /editor/api/bake/`name`.
    /// \pre `name` matches [a-z0-9_]+.
    [[nodiscard]] EditorReply startBake(std::string const& name);

    MapEditorSetup m_setup;
    std::string m_bake_name;
    std::optional<platform::LoggedChild> m_bake_child;
    std::optional<BakeResult> m_bake_result;
};

/// \brief True for targets this API answers: those starting with "/editor/". Pure.
[[nodiscard]] bool isMapEditorTarget(std::string_view target);

/// \brief The largest body accepted for `method target`: k_max_map_save_bytes for a PUT to a target
///   starting with "/editor/api/maps/", else `other`. Pure.
[[nodiscard]] std::size_t mapEditorBodyCap(std::string_view method, std::string_view target,
                                           std::size_t other);

}  // namespace unbound
