import { readFileSync } from "node:fs";
import type { Mysql2LockResolution } from "./mysql2-lock-resolution.contract.js";
import { contract } from '../src/contract-runtime.js'; /* augur-inject:import:6458efd5 */
import augurContract_69d4925c from './mysql2-lock-resolution.contract.js'; /* augur-inject:contract-predicate:d108f339 */

export function readMysql2LockResolution(): Mysql2LockResolution {
  const manifest = JSON.parse(readFileSync(new URL("../package.json", import.meta.url), "utf8")) as {
    dependencies?: { mysql2?: string };
  };
  const lockfile = JSON.parse(readFileSync(new URL("../package-lock.json", import.meta.url), "utf8")) as {
    packages: Record<string, { version?: string; dependencies?: { mysql2?: string } }>;
  };
  return {
    declaredRange: manifest.dependencies?.mysql2,
    lockedRange: lockfile.packages[""]?.dependencies?.mysql2,
    version: lockfile.packages["node_modules/mysql2"]?.version,
  };
}
// @ts-expect-error augur-inject
readMysql2LockResolution = contract(readMysql2LockResolution, { ...augurContract_69d4925c, contractId: 'C-55', mode: 'observe', sample: 1, where: 'contracts/mysql2-lock-resolution.ts:4', rule: 'contract-wrap', id: '69d4925c' }); /* augur-inject:contract-wrap:69d4925c */
