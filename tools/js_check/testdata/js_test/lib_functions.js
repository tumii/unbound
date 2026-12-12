/* The library's assertions, jsonDiff, readText/readBytes and the prelude, from passing tests. */

test("assertEqual passes on objects with different key order", function () {
  assertEqual({ a: 1, b: { c: [1, 2], d: "x" } }, { b: { d: "x", c: [1, 2] }, a: 1 });
});

test("assertEqual throws on arrays of different length", function () {
  assertThrows(function () { assertEqual([1, 2], [1, 2, 3]); });
});

test("assertEqual treats NaN as equal to NaN", function () {
  assertEqual(NaN, NaN);
});

test("assertEqual throws on typed arrays with a differing element", function () {
  assertThrows(function () { assertEqual(new Uint16Array([1, 2]), new Uint16Array([1, 3])); });
});

test("assertEqual passes on equal typed arrays", function () {
  assertEqual(new Uint16Array([1, 2]), new Uint16Array([1, 2]));
});

test("assertNear passes at exactly the tolerance", function () {
  assertNear(10.5, 10, 0.5);
  assertNear(9.5, 10, 0.5);
});

test("assertNear throws just beyond the tolerance", function () {
  assertThrows(function () { assertNear(10.5001, 10, 0.5); });
  assertThrows(function () { assertNear(9.4999, 10, 0.5); });
});

test("assertThrows returns the caught error", function () {
  var thrown = new Error("the one");
  var caught = assertThrows(function () { throw thrown; });
  assert(caught === thrown, "not the thrown error");
});

test("assertThrows throws when fn does not throw", function () {
  var threw = false;
  try {
    assertThrows(function () {});
  } catch (e) {
    threw = true;
  }
  assert(threw, "assertThrows accepted a function that does not throw");
});

test("assertThrows throws when the pattern does not match", function () {
  var threw = false;
  try {
    assertThrows(function () { throw new Error("apple"); }, /banana/);
  } catch (e) {
    threw = true;
  }
  assert(threw, "assertThrows accepted a non-matching error");
  assertThrows(function () { throw new Error("apple"); }, /apple/);
});

test("assert throws on a falsy condition", function () {
  assertThrows(function () { assert(0); });
  assertThrows(function () { assert(false, "named"); }, /named/);
});

test("jsonDiff of equal values is empty", function () {
  assertEqual(jsonDiff({ a: [1, { b: 2 }], c: "x" }, { c: "x", a: [1, { b: 2 }] }), []);
  assertEqual(jsonDiff(3, 3), []);
});

test("jsonDiff reports a dropped key", function () {
  var d = jsonDiff({ a: [{ b: 1, c: 2 }] }, { a: [{ b: 1 }] });
  assertEqual(d.length, 1);
  assertEqual(d[0].path, ".a.0.c");
  assertEqual(d[0].kind, "dropped");
});

test("jsonDiff reports an added key", function () {
  var d = jsonDiff({ a: [{ b: 1 }] }, { a: [{ b: 1, c: 2 }] });
  assertEqual(d.length, 1);
  assertEqual(d[0].path, ".a.0.c");
  assertEqual(d[0].kind, "added");
});

test("jsonDiff reports a changed nested value", function () {
  var d = jsonDiff({ a: [{ b: 1 }] }, { a: [{ b: 2 }] });
  assertEqual(d.length, 1);
  assertEqual(d[0].path, ".a.0.b");
  assertEqual(d[0].kind, "changed");
  assertEqual(d[0].a, 1);
  assertEqual(d[0].b, 2);
});

test("jsonDiff reports arrays of different length once at the array path", function () {
  var d = jsonDiff({ a: { list: [1, 2] } }, { a: { list: [1, 5, 3] } });
  assertEqual(d.length, 1);
  assertEqual(d[0].path, ".a.list");
  assertEqual(d[0].kind, "changed");
});

test("jsonDiff reports a type change as changed", function () {
  var d = jsonDiff({ a: 1 }, { a: "1" });
  assertEqual(d.length, 1);
  assertEqual(d[0].kind, "changed");
});

test("prelude window is globalThis", function () {
  assert(window === globalThis);
});

function roundTrip(s) {
  return new TextDecoder().decode(new TextEncoder().encode(s));
}

test("prelude TextEncoder/TextDecoder round-trip ASCII", function () {
  assertEqual(roundTrip("hello, map 42"), "hello, map 42");
});

test("prelude TextEncoder/TextDecoder round-trip multi-byte code points", function () {
  var s = "aé€\u{1F600}z";
  assertEqual(roundTrip(s), s);
  assertEqual(new TextEncoder().encode("é").length, 2);
  assertEqual(new TextEncoder().encode("€").length, 3);
  assertEqual(new TextEncoder().encode("\u{1F600}").length, 4);
});

test("prelude TextDecoder of nothing is empty", function () {
  assertEqual(new TextDecoder().decode(), "");
});

test("readText and readBytes of a missing path throw", function () {
  assertThrows(function () { readText("tools/js_check/testdata/js_test/does_not_exist.txt"); });
  assertThrows(function () { readBytes("tools/js_check/testdata/js_test/does_not_exist.bin"); });
});
