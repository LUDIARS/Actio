import { contract } from '../../../src/contract-runtime.js'; /* augur-inject:import:9792088b */
import augurContract_0e0b652d from '../../../contracts/task-deadline.contract.ts'; /* augur-inject:contract-predicate:d8df490a */
// The planning API compares UTC calendar days in YYYY-MM-DD form.
const MIN_DEADLINE_SECONDS = -62_135_596_800; // 0001-01-01T00:00:00Z
const MAX_DEADLINE_SECONDS = 253_402_300_799; // 9999-12-31T23:59:59Z

export function isDeadlineSeconds(value: unknown): value is number {
  return typeof value === "number" && Number.isSafeInteger(value)
    && value >= MIN_DEADLINE_SECONDS && value <= MAX_DEADLINE_SECONDS;
}

/** Numeric API deadlines are Unix seconds. Dates supplied as text retain the existing date parser. */
export function parseTaskDeadline(value: unknown): Date | null {
  if (typeof value === "string") {
    if (/^[+-]?\d+(?:\.\d+)?$/.test(value.trim())) return null;
    value = Math.floor(Date.parse(value) / 1000);
  }
  return isDeadlineSeconds(value) ? new Date(value * 1000) : null;
}
// @ts-expect-error augur-inject
parseTaskDeadline = contract(parseTaskDeadline, { ...augurContract_0e0b652d, contractId: 'C-54', mode: 'observe', sample: 1, where: 'modules/task/validation/deadline.ts:11', rule: 'contract-wrap', id: '0e0b652d' }); /* augur-inject:contract-wrap:0e0b652d */
