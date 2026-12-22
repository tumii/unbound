// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.server: the HTTP client for the configure server's map editor
 * endpoints (serve/map_editor_api.hpp), DOM-free. Addresses are relative to
 * the page, which that server serves as well. Every function but available()
 * talks to it and must only be called when available() is true -- under
 * file:// there is no server to talk to and no fetch is ever issued. Classic
 * script: attaches Editor.server; needs frames.js (Editor.frames).
 */
(function () {
  "use strict";

  /** \brief True when the page is served over http(s), i.e. by the configure server; every other
   *   function here must only be called when this is true. */
  function available() {
    return location.protocol === "http:" || location.protocol === "https:";
  }

  function errorFromResponse(response) {
    return response.json().then(function (body) {
      return new Error((body && body.error) || response.statusText);
    }, function () {
      return new Error(response.statusText);
    });
  }

  /** \brief GET api/maps -> Promise<Array<string>> of map names, sorted. Rejects with Error(message)
   *   on a non-200 or network failure. */
  function listMaps() {
    return fetch("api/maps", { cache: "no-store" }).then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.json();
    }).then(function (body) {
      return body.maps;
    });
  }

  /** \brief GET api/maps/<name> -> Promise<{name: Uint8Array}> of the map source's files. Rejects
   *   with Error(server's "error" field, or the HTTP status text) on non-200 and with
   *   Error("bad map data") on a body that is not frames. */
  function fetchFiles(name) {
    return fetch("api/maps/" + encodeURIComponent(name), { cache: "no-store" }).then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.arrayBuffer();
    }).then(function (buf) {
      return Editor.frames.decode(new Uint8Array(buf));
    });
  }

  /** \brief PUT api/maps/<name> with `entries` ({name: Uint8Array}) as frames ->
   *   Promise<{written, dir}>. Rejects with Error(server's "error" field, or the HTTP status text)
   *   on non-200. */
  function putFiles(name, entries) {
    return fetch("api/maps/" + encodeURIComponent(name), {
      method: "PUT",
      body: Editor.frames.encode(entries),
    }).then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.json();
    });
  }

  /** \brief POST api/bake/<name> -> Promise<void>; rejects with Error("bake already running") on
   *   409, with Error(server's "error" field, or the HTTP status text) on any other failure. */
  function startBake(name) {
    return fetch("api/bake/" + encodeURIComponent(name), { method: "POST" }).then(function (response) {
      if (response.status === 409) throw new Error("bake already running");
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return undefined;
    });
  }

  /** \brief GET api/bake -> Promise<status object as the server returns it>. */
  function bakeStatus() {
    return fetch("api/bake", { cache: "no-store" }).then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.json();
    });
  }

  window.Editor = window.Editor || {};
  window.Editor.server = {
    available: available,
    listMaps: listMaps,
    fetchFiles: fetchFiles,
    putFiles: putFiles,
    startBake: startBake,
    bakeStatus: bakeStatus,
  };
})();
