// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.png: grayscale PNG decode/encode for the browser map editor.
 * Stdlib-only: the Compression Streams API
 * (CompressionStream/DecompressionStream 'deflate', i.e. zlib-wrapped
 * DEFLATE -- PNG's own IDAT framing) does the (de)compression; everything
 * else (chunk framing, scanline filtering, CRC32) is hand-rolled so the
 * file has no third-party dependency. Classic script: attaches Editor.png,
 * no exports.
 */
(function () {
  "use strict";

  var PNG_SIGNATURE = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];

  /** \brief CRC32 (zlib polynomial) of `bytes`, the same algorithm PNG chunks and zip entries
   *   both use. Pure. */
  // ISSUE 26-09-12-02 Map editor JS: shared CRC32, Z-fit caching, pollBake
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

  /** \brief Inflates a zlib (RFC 1950) stream, PNG IDAT's own framing. */
  async function inflateZlib(bytes) {
    var stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("deflate"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
  }

  /** \brief Deflates to a zlib (RFC 1950) stream, PNG IDAT's own framing. */
  async function deflateZlib(bytes) {
    var stream = new Blob([bytes]).stream().pipeThrough(new CompressionStream("deflate"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
  }

  /** \brief The PNG Paeth predictor: picks whichever of a, b, c is closest to a + b - c. */
  function paeth(a, b, c) {
    var p = a + b - c;
    var pa = Math.abs(p - a);
    var pb = Math.abs(p - b);
    var pc = Math.abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
  }

  /** \brief Reverses PNG's per-scanline filtering (all five filter types) over `raw` (one
   *   filter-type byte plus `width * bpp` sample bytes per row), returning the planar sample
   *   bytes (`height * width * bpp`, no filter bytes). */
  function unfilterScanlines(raw, width, height, bpp) {
    var stride = width * bpp;
    var out = new Uint8Array(stride * height);
    var rawOffset = 0;
    for (var y = 0; y < height; y += 1) {
      var filterType = raw[rawOffset];
      rawOffset += 1;
      var rowStart = y * stride;
      var prevRowStart = (y - 1) * stride;
      for (var x = 0; x < stride; x += 1) {
        var filt = raw[rawOffset + x];
        var a = x >= bpp ? out[rowStart + x - bpp] : 0;
        var b = y > 0 ? out[prevRowStart + x] : 0;
        var c = x >= bpp && y > 0 ? out[prevRowStart + x - bpp] : 0;
        var value;
        switch (filterType) {
          case 0:
            value = filt;
            break;
          case 1:
            value = filt + a;
            break;
          case 2:
            value = filt + b;
            break;
          case 3:
            value = filt + Math.floor((a + b) / 2);
            break;
          case 4:
            value = filt + paeth(a, b, c);
            break;
          default:
            throw new Error("unsupported PNG: filter type " + filterType);
        }
        out[rowStart + x] = value & 0xff;
      }
      rawOffset += stride;
    }
    return out;
  }

  /** \brief Decode a PNG into {width, height, bitDepth, samples}; samples is a
   *  Uint16Array (16-bit) or Uint8Array (8-bit) in PNG row order (row 0 = top).
   *  \pre color type 0 (grayscale), bit depth 8 or 16, no interlace -- anything
   *  else rejects with Error('unsupported PNG: ...'). Handles all five filter
   *  types. Async (DecompressionStream('deflate')). */
  async function decodeGray(bytes) {
    for (var i = 0; i < PNG_SIGNATURE.length; i += 1) {
      if (bytes[i] !== PNG_SIGNATURE[i]) throw new Error("unsupported PNG: bad signature");
    }
    var view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    var offset = 8;
    var width = 0;
    var height = 0;
    var bitDepth = 0;
    var colorType = 0;
    var interlace = 0;
    var sawIhdr = false;
    var idatParts = [];
    while (offset + 8 <= bytes.length) {
      var length = view.getUint32(offset, false);
      var type = String.fromCharCode(
        bytes[offset + 4], bytes[offset + 5], bytes[offset + 6], bytes[offset + 7]);
      var dataStart = offset + 8;
      if (type === "IHDR") {
        sawIhdr = true;
        width = view.getUint32(dataStart, false);
        height = view.getUint32(dataStart + 4, false);
        bitDepth = bytes[dataStart + 8];
        colorType = bytes[dataStart + 9];
        interlace = bytes[dataStart + 12];
      } else if (type === "IDAT") {
        idatParts.push(bytes.subarray(dataStart, dataStart + length));
      } else if (type === "IEND") {
        break;
      }
      offset = dataStart + length + 4;
    }
    if (!sawIhdr) throw new Error("unsupported PNG: missing IHDR");
    if (colorType !== 0 || (bitDepth !== 8 && bitDepth !== 16) || interlace !== 0) {
      throw new Error(
        "unsupported PNG: color type " + colorType + ", bit depth " + bitDepth +
        ", interlace " + interlace);
    }

    var idatTotal = 0;
    for (var p = 0; p < idatParts.length; p += 1) idatTotal += idatParts[p].length;
    var idat = new Uint8Array(idatTotal);
    var idatOffset = 0;
    for (var q = 0; q < idatParts.length; q += 1) {
      idat.set(idatParts[q], idatOffset);
      idatOffset += idatParts[q].length;
    }

    var bpp = bitDepth === 16 ? 2 : 1;
    var raw = await inflateZlib(idat);
    var planar = unfilterScanlines(raw, width, height, bpp);

    var samples = bitDepth === 16 ? new Uint16Array(width * height) : new Uint8Array(width * height);
    if (bitDepth === 16) {
      for (var s = 0; s < samples.length; s += 1) {
        samples[s] = (planar[s * 2] << 8) | planar[s * 2 + 1];
      }
    } else {
      samples.set(planar);
    }
    return { width: width, height: height, bitDepth: bitDepth, samples: samples };
  }

  function chunk(type, data) {
    var typeBytes = new Uint8Array(4);
    for (var i = 0; i < 4; i += 1) typeBytes[i] = type.charCodeAt(i);
    var body = new Uint8Array(typeBytes.length + data.length);
    body.set(typeBytes, 0);
    body.set(data, typeBytes.length);
    var out = new Uint8Array(4 + body.length + 4);
    var view = new DataView(out.buffer);
    view.setUint32(0, data.length, false);
    out.set(body, 4);
    view.setUint32(4 + body.length, crc32(body), false);
    return out;
  }

  /** \brief Encode a grayscale PNG (bitDepth 8 or 16, filter 0 on every row,
   *  zlib via CompressionStream('deflate')). decodeGray(encodeGray(x)) equals x. */
  async function encodeGray(width, height, bitDepth, samples) {
    var bpp = bitDepth === 16 ? 2 : 1;
    var stride = width * bpp;
    var raw = new Uint8Array((stride + 1) * height);
    for (var y = 0; y < height; y += 1) {
      var rowStart = y * (stride + 1);
      raw[rowStart] = 0;
      for (var x = 0; x < width; x += 1) {
        var value = samples[y * width + x];
        if (bitDepth === 16) {
          raw[rowStart + 1 + x * 2] = (value >> 8) & 0xff;
          raw[rowStart + 1 + x * 2 + 1] = value & 0xff;
        } else {
          raw[rowStart + 1 + x] = value & 0xff;
        }
      }
    }
    var compressed = await deflateZlib(raw);

    var ihdr = new Uint8Array(13);
    var ihdrView = new DataView(ihdr.buffer);
    ihdrView.setUint32(0, width, false);
    ihdrView.setUint32(4, height, false);
    ihdr[8] = bitDepth;
    ihdr[9] = 0;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;

    var signature = new Uint8Array(PNG_SIGNATURE);
    var ihdrChunk = chunk("IHDR", ihdr);
    var idatChunk = chunk("IDAT", compressed);
    var iendChunk = chunk("IEND", new Uint8Array(0));

    var total = signature.length + ihdrChunk.length + idatChunk.length + iendChunk.length;
    var out = new Uint8Array(total);
    var o = 0;
    out.set(signature, o); o += signature.length;
    out.set(ihdrChunk, o); o += ihdrChunk.length;
    out.set(idatChunk, o); o += idatChunk.length;
    out.set(iendChunk, o); o += iendChunk.length;
    return out;
  }

  window.Editor = window.Editor || {};
  window.Editor.png = { decodeGray: decodeGray, encodeGray: encodeGray };
})();
