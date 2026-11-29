import { expect, it } from "vitest";
import { parseTaskDeadline } from "../../modules/task/validation/deadline.js";

it("normalizes textual deadlines and accepts integral Unix seconds", () => {
  const seconds = Date.parse("2026-11-29T00:00:00Z") / 1000;
  expect(parseTaskDeadline(seconds)?.toISOString()).toBe("2026-11-29T00:00:00.000Z");
  expect(parseTaskDeadline("2026-11-29T09:00:00.456+09:00")?.getTime()).toBe(seconds * 1000);
  expect(parseTaskDeadline(0)?.getTime()).toBe(0);
});

it.each([NaN, Infinity, 1.5, 1_794_000_000_000, "1794000000000", "invalid", [], false])(
  "rejects invalid second-based deadlines (%j)", value => expect(parseTaskDeadline(value)).toBeNull(),
);
