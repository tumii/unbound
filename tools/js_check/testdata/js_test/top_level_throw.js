/* The main file throws while it is evaluated: exit 1. */
test("never runs", function () {});
throw new Error("top level");
