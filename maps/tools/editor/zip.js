// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.zip: minimal zip reader/writer for the browser map editor.
 * Supports stored (0) and deflate (8) entries only
 * -- the same subset maps/tools/map_pack.py produces and requires. Deflate
 * here is RAW DEFLATE (RFC 1951, zip's own framing), unlike png.js's
 * zlib-wrapped stream. Classic script: attaches Editor.zip, no exports.
 */
(function () {
  "use strict";

  var EOCD_SIGNATURE = 0x06054b50;
  var CENTRAL_SIGNATURE = 0x02014b50;
  var LOCAL_SIGNATURE = 0x04034b50;

  /** \brief True when `name` is a safe zip/bundle entry name: relative, no leading '/', no '..'
   *   path component -- the same rule map_pack.py's unpack_bytes enforces. */
  function isSafeEntryName(name) {
    if (name.length === 0 || name.charAt(0) === "/") return false;
    var parts = name.split("/");
    for (var i = 0; i < parts.length; i += 1) {
      if (parts[i] === "..") return false;
    }
    return true;
  }

  async function inflateRaw(bytes) {
    var stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("deflate-raw"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
  }

  async function deflateRaw(bytes) {
    var stream = new Blob([bytes]).stream().pipeThrough(new CompressionStream("deflate-raw"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
  }

  function findEndOfCentralDirectory(bytes, view) {
    var minLength = 22;
    for (var offset = bytes.length - minLength; offset >= 0; offset -= 1) {
      if (view.getUint32(offset, true) === EOCD_SIGNATURE) return offset;
    }
    throw new Error("unsupported zip: no end-of-central-directory record");
  }

  /** \brief Read a zip's file entries as {name: Uint8Array}; supports methods 0
   *   and 8, rejects Error('unsupported zip: ...') otherwise (encryption, zip64,
   *   other methods); skips directory entries; rejects names with '..' or a
   *   leading '/'. */
  async function read(bytes) {
    var view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    var eocdOffset = findEndOfCentralDirectory(bytes, view);
    var entryCount = view.getUint16(eocdOffset + 10, true);
    var centralDirOffset = view.getUint32(eocdOffset + 16, true);

    var out = {};
    var offset = centralDirOffset;
    for (var i = 0; i < entryCount; i += 1) {
      var signature = view.getUint32(offset, true);
      if (signature !== CENTRAL_SIGNATURE) {
        throw new Error("unsupported zip: bad central directory entry");
      }
      var flags = view.getUint16(offset + 8, true);
      var method = view.getUint16(offset + 10, true);
      var compressedSize = view.getUint32(offset + 20, true);
      var uncompressedSize = view.getUint32(offset + 24, true);
      var nameLength = view.getUint16(offset + 28, true);
      var extraLength = view.getUint16(offset + 30, true);
      var commentLength = view.getUint16(offset + 32, true);
      var localHeaderOffset = view.getUint32(offset + 42, true);
      var name = new TextDecoder("utf-8").decode(bytes.subarray(offset + 46, offset + 46 + nameLength));
      offset += 46 + nameLength + extraLength + commentLength;

      if (name.charAt(name.length - 1) === "/") continue;
      if (flags & 0x1) throw new Error("unsupported zip: encrypted entry " + name);
      if (method !== 0 && method !== 8) {
        throw new Error("unsupported zip: compression method " + method + " for " + name);
      }
      if (compressedSize === 0xffffffff || uncompressedSize === 0xffffffff) {
        throw new Error("unsupported zip: zip64 entry " + name);
      }
      if (!isSafeEntryName(name)) throw new Error("unsafe zip entry name: " + name);

      var localNameLength = view.getUint16(localHeaderOffset + 26, true);
      var localExtraLength = view.getUint16(localHeaderOffset + 28, true);
      var dataStart = localHeaderOffset + 30 + localNameLength + localExtraLength;
      var compressed = bytes.subarray(dataStart, dataStart + compressedSize);

      out[name] = method === 8 ? await inflateRaw(compressed) : new Uint8Array(compressed);
    }
    return out;
  }

  /** \brief Write a zip with every entry deflated (method 8), CRC32 computed,
   *   timestamps fixed to 1980-01-01, entries in the given order. */
  async function write(entries) {
    var dosTime = 0;
    var dosDate = (1 << 5) | 1;

    var localParts = [];
    var centralParts = [];
    var offset = 0;

    for (var i = 0; i < entries.length; i += 1) {
      var entry = entries[i];
      var nameBytes = new TextEncoder().encode(entry.name);
      var data = entry.bytes;
      var compressed = await deflateRaw(data);
      var crc = crc32(data);

      var local = new Uint8Array(30 + nameBytes.length);
      var lv = new DataView(local.buffer);
      lv.setUint32(0, LOCAL_SIGNATURE, true);
      lv.setUint16(4, 20, true);
      lv.setUint16(6, 0, true);
      lv.setUint16(8, 8, true);
      lv.setUint16(10, dosTime, true);
      lv.setUint16(12, dosDate, true);
      lv.setUint32(14, crc, true);
      lv.setUint32(18, compressed.length, true);
      lv.setUint32(22, data.length, true);
      lv.setUint16(26, nameBytes.length, true);
      lv.setUint16(28, 0, true);
      local.set(nameBytes, 30);
      localParts.push(local, compressed);

      var central = new Uint8Array(46 + nameBytes.length);
      var cv = new DataView(central.buffer);
      cv.setUint32(0, CENTRAL_SIGNATURE, true);
      cv.setUint16(4, 20, true);
      cv.setUint16(6, 20, true);
      cv.setUint16(8, 0, true);
      cv.setUint16(10, 8, true);
      cv.setUint16(12, dosTime, true);
      cv.setUint16(14, dosDate, true);
      cv.setUint32(16, crc, true);
      cv.setUint32(20, compressed.length, true);
      cv.setUint32(24, data.length, true);
      cv.setUint16(28, nameBytes.length, true);
      cv.setUint16(30, 0, true);
      cv.setUint16(32, 0, true);
      cv.setUint16(34, 0, true);
      cv.setUint16(36, 0, true);
      cv.setUint32(38, 0x81a40000, true);
      cv.setUint32(42, offset, true);
      central.set(nameBytes, 46);
      centralParts.push(central);

      offset += local.length + compressed.length;
    }

    var centralStart = offset;
    var centralSize = 0;
    for (var c = 0; c < centralParts.length; c += 1) centralSize += centralParts[c].length;

    var eocd = new Uint8Array(22);
    var ev = new DataView(eocd.buffer);
    ev.setUint32(0, EOCD_SIGNATURE, true);
    ev.setUint16(4, 0, true);
    ev.setUint16(6, 0, true);
    ev.setUint16(8, entries.length, true);
    ev.setUint16(10, entries.length, true);
    ev.setUint32(12, centralSize, true);
    ev.setUint32(16, centralStart, true);
    ev.setUint16(20, 0, true);

    var parts = localParts.concat(centralParts, [eocd]);
    var total = 0;
    for (var p = 0; p < parts.length; p += 1) total += parts[p].length;
    var out = new Uint8Array(total);
    var o = 0;
    for (var q = 0; q < parts.length; q += 1) {
      out.set(parts[q], o);
      o += parts[q].length;
    }
    return out;
  }

  function crc32(bytes) {
    var crc = 0xffffffff;
    for (var i = 0; i < bytes.length; i += 1) {
      crc ^= bytes[i];
      for (var bit = 0; bit < 8; bit += 1) {
        var mask = -(crc & 1);
        crc = (crc >>> 1) ^ (0xedb88320 & mask);
      }
    }
    return (crc ^ 0xffffffff) >>> 0;
  }

  window.Editor = window.Editor || {};
  window.Editor.zip = { read: read, write: write };
})();
