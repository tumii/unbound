/* The browser globals the editor's classic scripts expect, for QuickJS:
 *  - `window` is `globalThis`;
 *  - `TextEncoder().encode(string)` gives the UTF-8 bytes as a Uint8Array;
 *  - `TextDecoder().decode(bytes)` decodes UTF-8 from a Uint8Array or ArrayBuffer (an empty or
 *    missing argument gives "").
 * Defines each only where the engine lacks it. No `document`, `location`, `fetch` or
 * Compression Streams: code that needs them is not testable here. */
(function () {
  if (typeof globalThis.window === "undefined") globalThis.window = globalThis;

  if (typeof globalThis.TextEncoder === "undefined") {
    globalThis.TextEncoder = function TextEncoder() {};
    globalThis.TextEncoder.prototype.encode = function (string) {
      var bytes = [];
      var text = String(string === undefined ? "" : string);
      for (var i = 0; i < text.length; i += 1) {
        var code = text.codePointAt(i);
        if (code > 0xffff) i += 1;
        if (code < 0x80) {
          bytes.push(code);
        } else if (code < 0x800) {
          bytes.push(0xc0 | (code >> 6), 0x80 | (code & 63));
        } else if (code < 0x10000) {
          bytes.push(0xe0 | (code >> 12), 0x80 | ((code >> 6) & 63), 0x80 | (code & 63));
        } else {
          bytes.push(
            0xf0 | (code >> 18), 0x80 | ((code >> 12) & 63), 0x80 | ((code >> 6) & 63),
            0x80 | (code & 63));
        }
      }
      return new Uint8Array(bytes);
    };
  }

  if (typeof globalThis.TextDecoder === "undefined") {
    globalThis.TextDecoder = function TextDecoder() {};
    globalThis.TextDecoder.prototype.decode = function (input) {
      if (!input) return "";
      var bytes = input instanceof ArrayBuffer ? new Uint8Array(input) :
        new Uint8Array(input.buffer, input.byteOffset, input.byteLength);
      var out = "";
      var i = 0;
      while (i < bytes.length) {
        var b = bytes[i];
        var code;
        var extra;
        if (b < 0x80) { code = b; extra = 0; }
        else if (b >= 0xf0) { code = b & 7; extra = 3; }
        else if (b >= 0xe0) { code = b & 15; extra = 2; }
        else { code = b & 31; extra = 1; }
        for (var k = 1; k <= extra; k += 1) code = (code << 6) | (bytes[i + k] & 63);
        out += String.fromCodePoint(code);
        i += extra + 1;
      }
      return out;
    };
  }
})();
