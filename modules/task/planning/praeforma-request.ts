import { contract } from '../../../src/contract-runtime.js'; /* augur-inject:import:a491c7b2 */
import augurContract_924de941 from '../../../contracts/praeforma-request-headers.contract.js'; /* augur-inject:contract-predicate:0b0c4ff2 */
/**
 * Headers for requests to the operator-configured Pf. Pf's personal mode requires `Origin` on state-changing requests
 * and accepts its own origin, so writes carry the PRAEFORMA_URL origin (design §8.2, §9 AT-PFR-5). Reads stay as before.
 */
export function praeformaRequestHeaders(baseUrl: string, token: string | undefined, method: string): Record<string, string> {
  const headers: Record<string, string> = {};
  if (token) headers.Authorization = `Bearer ${token}`;
  if (method.toUpperCase() !== "GET") {
    headers.Origin = new URL(baseUrl).origin;
    headers["Content-Type"] = "application/json";
  }
  return headers;
}
// @ts-expect-error augur-inject
praeformaRequestHeaders = contract(praeformaRequestHeaders, { ...augurContract_924de941, contractId: 'C-60', mode: 'observe', sample: 1, where: 'modules/task/planning/praeforma-request.ts:5', rule: 'contract-wrap', id: '924de941' }); /* augur-inject:contract-wrap:924de941 */
