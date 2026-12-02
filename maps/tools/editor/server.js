// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.server: the HTTP client for map_editor_server.py,
 * DOM-free. Every function but available() talks to the server started by
 * ./run_map_editor and must only be called when available() is true -- under
 * file:// there is no server to talk to and no fetch is ever issued. Classic
 * script: attaches Editor.server, no exports.
 */
(function () {
  "use strict";

  /** \brief True when the page is served over http(s), i.e. by run_map_editor; every other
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

  /** \brief GET /api/maps -> Promise<Array<string>> of map stems, sorted. Rejects with Error(message)
   *   on a non-200 or network failure. */
  function listMaps() {
    return fetch("/api/maps").then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.json();
    }).then(function (body) {
      return body.maps.map(function (entry) { return entry.name; });
    });
  }

  /** \brief GET /maps/<name>.unbmap -> Promise<Uint8Array> of the packed bundle. Rejects on non-200. */
  function fetchBundle(name) {
    return fetch("/maps/" + encodeURIComponent(name) + ".unbmap").then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.arrayBuffer();
    }).then(function (buf) {
      return new Uint8Array(buf);
    });
  }

  /** \brief PUT /maps/<name>.unbmap with bytes -> Promise<{written, dir}>. Rejects with
   *   Error(server's "error" field, or the HTTP status text) on non-200. */
  function putBundle(name, bytes) {
    return fetch("/maps/" + encodeURIComponent(name) + ".unbmap", {
      method: "PUT",
      body: bytes,
    }).then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.json();
    });
  }

  /** \brief POST /api/bake/<name> -> Promise<void>; rejects with Error("bake already running") on 409. */
  function startBake(name) {
    return fetch("/api/bake/" + encodeURIComponent(name), { method: "POST" }).then(function (response) {
      if (response.status === 409) throw new Error("bake already running");
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return undefined;
    });
  }

  /** \brief GET /api/bake -> Promise<status object as the server returns it>. */
  function bakeStatus() {
    return fetch("/api/bake").then(function (response) {
      if (!response.ok) return errorFromResponse(response).then(function (err) { throw err; });
      return response.json();
    });
  }

  window.Editor = window.Editor || {};
  window.Editor.server = {
    available: available,
    listMaps: listMaps,
    fetchBundle: fetchBundle,
    putBundle: putBundle,
    startBake: startBake,
    bakeStatus: bakeStatus,
  };
})();
