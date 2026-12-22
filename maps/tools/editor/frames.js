// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.frames: a map source's files as one request or response body, the form
 * serve/map_editor_api.hpp defines ("Frames"). Pure; needs only TextEncoder and
 * TextDecoder. Classic script: attaches Editor.frames.
 */
(function () {
  "use strict";

  var NEWLINE = 10;

  /** \brief The bytes of `entries` ({name: Uint8Array}) as frames: per file
   *   "<byte count> <name>\n" (the name as UTF-8) and then the bytes. The files come sorted by
   *   name in JavaScript string order (UTF-16 code units); the server takes any order. No files
   *   gives an empty array.
   *  \pre No name is empty or contains a newline. */
  function encode(entries) {
    var parts = [];
    var total = 0;
    Object.keys(entries).sort().forEach(function (name) {
      var header = new TextEncoder().encode(entries[name].length + " " + name + "\n");
      parts.push(header, entries[name]);
      total += header.length + entries[name].length;
    });
    var out = new Uint8Array(total);
    var offset = 0;
    parts.forEach(function (part) {
      out.set(part, offset);
      offset += part.length;
    });
    return out;
  }

  /** \brief The files in `bytes` (a Uint8Array), the inverse of encode: {name: Uint8Array}, each
   *   array a copy. An empty array gives no files; the frames may come in any order. The result
   *   has no prototype, so every name, "__proto__" too, is a plain key.
   *  \detail Throws Error("bad map data") when a header has no newline, its count is not a decimal
   *    number followed by one space and a non-empty name, a file runs past the end, or a name
   *    repeats. The name is everything after the first space, so it may hold spaces. A name that
   *    is not UTF-8 is not an error: each invalid byte sequence reads as U+FFFD, so a save writes
   *    such a file a second time under the changed name and leaves the old one. */
  function decode(bytes) {
    var entries = Object.create(null);
    var offset = 0;
    while (offset < bytes.length) {
      var headerEnd = bytes.indexOf(NEWLINE, offset);
      if (headerEnd === -1) throw new Error("bad map data");
      var header = /^([0-9]+) ([^]+)$/.exec(
        new TextDecoder().decode(bytes.subarray(offset, headerEnd)));
      if (!header) throw new Error("bad map data");
      var start = headerEnd + 1;
      var end = start + Number(header[1]);
      if (end > bytes.length || header[2] in entries) {
        throw new Error("bad map data");
      }
      entries[header[2]] = bytes.slice(start, end);
      offset = end;
    }
    return entries;
  }

  window.Editor = window.Editor || {};
  window.Editor.frames = { encode: encode, decode: decode };
})();
