import { expect, it } from "vitest";
import policy from "../../contracts/mysql2-lock-resolution.contract.js";
import { readMysql2LockResolution } from "../../contracts/mysql2-lock-resolution.js";
import { flushContractLogs } from "../../src/contract-runtime.js";

it("locks mysql2 to a patched stable release within the existing dependency range", async () => {
  const resolution = readMysql2LockResolution();
  await flushContractLogs();
  expect(policy.post(resolution)).toBe(true);
});
