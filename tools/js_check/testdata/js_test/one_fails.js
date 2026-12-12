/* Three tests, the middle one fails an assertEqual: exit 1, the others still pass. */
test("first", function () { assertEqual(1, 1); });
test("middle", function () { assertEqual({ a: 1 }, { a: 2 }); });
test("last", function () { assertEqual("x", "x"); });
