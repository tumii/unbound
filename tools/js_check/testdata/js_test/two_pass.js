/* Two passing tests, the second async: exit 0. */
test("sync passes", function () { assert(true); });
test("async passes", async function () {
  var v = await Promise.resolve(3);
  assertEqual(v, 3);
});
