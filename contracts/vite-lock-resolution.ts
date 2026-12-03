import { readFileSync } from "node:fs";
import type { ViteLockResolution } from "./vite-lock-resolution.contract.js";
import { contract } from '../src/contract-runtime.js'; /* augur-inject:import:ab3446ba */
import augurContract_aadbafc1 from './vite-lock-resolution.contract.js'; /* augur-inject:contract-predicate:2a30567e */

interface LockedPackage {
  version?: string;
  dependencies?: Record<string, string>;
  devDependencies?: Record<string, string>;
}

export function readViteLockResolution(): ViteLockResolution {
  const lockfile = JSON.parse(readFileSync(new URL("../package-lock.json", import.meta.url), "utf8")) as {
    packages: Record<string, LockedPackage>;
  };
  const packages = lockfile.packages;
  return {
    vestigiumRange: packages["lib/vestigium"]?.devDependencies?.vite,
    vestigiumVersion: packages["node_modules/vite"]?.version,
    vitestRange: packages["node_modules/vitest"]?.dependencies?.vite,
    vitestVersion: packages["node_modules/vitest/node_modules/vite"]?.version,
  };
}
// @ts-expect-error augur-inject
readViteLockResolution = contract(readViteLockResolution, { ...augurContract_aadbafc1, contractId: 'C-56', mode: 'observe', sample: 1, where: 'contracts/vite-lock-resolution.ts:10', rule: 'contract-wrap', id: 'aadbafc1' }); /* augur-inject:contract-wrap:aadbafc1 */
