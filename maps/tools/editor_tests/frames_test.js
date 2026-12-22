/* Editor.frames: a map source's files as one body and back, as the configure server reads and
 * writes it (serve/map_editor_api.hpp, "Frames"). */
var F = Editor.frames;

// One byte per character of `text`, which holds no character above \xFF.
function bytesOf(text) {
  return Uint8Array.from(text, function (c) { return c.charCodeAt(0); });
}

function assertRoundTrip(entries, message) {
  assertEqual(F.decode(F.encode(entries)), entries, message);
}

function assertBad(text, message) {
  try {
    F.decode(bytesOf(text));
  } catch (e) {
    assertEqual(e.message, "bad map data", message);
    return;
  }
  throw new Error("no throw: " + message);
}

test("no files are an empty body, both ways", function () {
  assertEqual(F.encode({}), new Uint8Array(0));
  assertEqual(F.decode(new Uint8Array(0)), {});
});

test("files come back from their frames unchanged", function () {
  assertRoundTrip({ "empty.txt": new Uint8Array(0) }, "one empty file");
  assertRoundTrip({ "a.bin": bytesOf("\n\x00\n3 b.bin\nabc\x00\r\n\xFF") }, "newlines and NULs");
  assertRoundTrip({ "sub/deep/a.bin": bytesOf("x") }, "nested name");
  assertRoundTrip({ "two words .txt": bytesOf("x") }, "spaces in the name");
  assertRoundTrip({ "h\u00fcgel/\u5c71 \ud83d\ude80.png": bytesOf("abc") }, "non-ASCII name");
  assertRoundTrip({
    "demo.json": bytesOf("{}"),
    "empty.txt": new Uint8Array(0),
    "sub/a.bin": bytesOf("\n\n"),
    "z.bin": bytesOf("\x00"),
  }, "several files");
});

// SaveAcceptsTheEditorsBytesAndOpenReturnsThem in serve/map_editor_api_test.cc gives the server
// the same bytes: change both together.
test("the encoding the server reads, byte for byte", function () {
  var entries = {
    "sub/\u00fc.bin": bytesOf("\x00\n7 \xFF"),
    "empty.txt": new Uint8Array(0),
    "demo.json": bytesOf("{}\n"),
  };
  var body = bytesOf("3 demo.json\n{}\n0 empty.txt\n5 sub/\xC3\xBC.bin\n\x00\n7 \xFF");
  assertEqual(F.encode(entries), body);
  assertEqual(F.decode(body), entries);
});

test("frames are sorted by name whatever the insertion order", function () {
  var sorted = bytesOf("1 B\nx1 a-b\nx1 a/b\nx1 a0\nx1 b\nx");
  [["B", "a-b", "a/b", "a0", "b"], ["b", "a0", "a/b", "a-b", "B"], ["a/b", "b", "B", "a0", "a-b"]]
    .forEach(function (names) {
      var entries = {};
      names.forEach(function (name) { entries[name] = bytesOf("x"); });
      assertEqual(F.encode(entries), sorted, names.join(" "));
    });
});

test("decode takes frames in any order", function () {
  assertEqual(F.decode(bytesOf("1 b\n21 a\n1")), { a: bytesOf("1"), b: bytesOf("2") });
});

test("decode refuses malformed frames", function () {
  assertBad("3 a.png", "no line end");
  assertBad("\n", "empty header");
  assertBad(" a.png\nabc", "missing count");
  assertBad("a.png\nabc", "only a name");
  assertBad("3\nabc", "only a count");
  assertBad("3 \nabc", "empty name");
  assertBad("three a.png\nabc", "non-numeric count");
  assertBad("-3 a.png\nabc", "negative count");
  assertBad("+3 a.png\nabc", "signed count");
  assertBad("0x3 a.png\nabc", "hexadecimal count");
  assertBad("3.0 a.png\nabc", "fractional count");
  assertBad(" 3 a.png\nabc", "space before the count");
  assertBad("3\ta.png\nabc", "tab for the space");
  assertBad("4 a.png\nabc", "one byte past the end");
  assertBad("99999999999999999999999999 a.png\nabc", "count far past the end");
  assertBad("1 a.png\nx1 a.png\nx", "repeated name");
  assertBad("3 a.png\nabcd", "a byte after the last file");
  assertBad("3 a.png\nabc\n", "a line end after the last file");
  assertBad("3 a.png\nabc\n3 b.png\nabc", "a line end between files");
});

test("names an object has by itself are ordinary file names", function () {
  ["__proto__", "constructor"].forEach(function (name) {
    var entries = { "a.bin": bytesOf("1") };
    // Plain assignment to __proto__ would set the prototype instead of adding a key.
    Object.defineProperty(entries, name, { value: bytesOf("abc"), enumerable: true });
    var decoded = F.decode(F.encode(entries));
    assertEqual(Object.keys(decoded).sort(), ["a.bin", name].sort(), name);
    assertEqual(decoded[name], bytesOf("abc"), name);
    assertBad("1 " + name + "\nx1 " + name + "\nx", "repeated " + name);
  });
});

test("decoded files are copies of the input", function () {
  var body = bytesOf("3 a\nabc3 b\ndef");
  var entries = F.decode(body);
  body.fill(0);
  assertEqual(entries, { a: bytesOf("abc"), b: bytesOf("def") });
});
