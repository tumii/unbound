/* An async test whose promise rejects: exit 1. */
test("rejects", async function () {
  await Promise.resolve();
  throw new Error("boom");
});
