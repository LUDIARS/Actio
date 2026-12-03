import { expect, it } from "vitest";
import policy from "../../contracts/vite-lock-resolution.contract.js";
import { readViteLockResolution } from "../../contracts/vite-lock-resolution.js";
import { flushContractLogs } from "../../src/contract-runtime.js";

it("locks Vestigium and Vitest to their compatible patched Vite versions", async () => {
  const resolution = readViteLockResolution();
  await flushContractLogs();
  expect(policy.post(resolution)).toBe(true);
});
