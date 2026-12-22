/** Decisions around a Pf revision task before and after the Actio registration (design §9 AT-PFR-2, AT-PFR-4). */
import type { PfRevisionTask, RevisionTaskPatch } from "./revision-task-schema.js";
import { contract } from '../../../src/contract-runtime.js'; /* augur-inject:import:010cd73f */
import augurContract_b7be6d28 from '../../../contracts/revision-writeback.contract.js'; /* augur-inject:contract-predicate:f10ad88a */
import augurContract_b145dc10 from '../../../contracts/revision-admission.contract.js'; /* augur-inject:contract-predicate:9a28c431 */

/** AT-PFR-2: a task closed in Pf is not registered. Returns the refusal message, or null when it may be registered. */
export function admitRevisionRegistration(task: Pick<PfRevisionTask, "status">): string | null {
  if (task.status === "resolved") return "Pf で対応済みの仕様修正タスクは登録できません";
  if (task.status === "rejected") return "Pf で却下された仕様修正タスクは登録できません";
  return null;
}
// @ts-expect-error augur-inject
admitRevisionRegistration = contract(admitRevisionRegistration, { ...augurContract_b145dc10, contractId: 'C-61', mode: 'observe', sample: 1, where: 'modules/task/planning/revision-writeback.ts:5', rule: 'contract-wrap', id: 'b145dc10' }); /* augur-inject:contract-wrap:b145dc10 */

/**
 * AT-PFR-4: the write-back uses the revision read for AT-PFR-2. An open task is taken (`in_progress`) with the Actio
 * reference; a task another process already took only receives the reference, and its assignee is left alone.
 * Nothing is written when the reference is already there or the task is closed.
 */
export function planRevisionWriteback(task: Pick<PfRevisionTask, "status" | "revision" | "externalRef">, actioTaskId: string): RevisionTaskPatch | null {
  const externalRef = `actio:${actioTaskId}`;
  if (task.status === "open") return { expectedRevision: task.revision, status: "in_progress", externalRef };
  if (task.status === "in_progress" && task.externalRef !== externalRef) return { expectedRevision: task.revision, externalRef };
  return null;
}
// @ts-expect-error augur-inject
planRevisionWriteback = contract(planRevisionWriteback, { ...augurContract_b7be6d28, contractId: 'C-59', mode: 'observe', sample: 1, where: 'modules/task/planning/revision-writeback.ts:16', rule: 'contract-wrap', id: 'b7be6d28' }); /* augur-inject:contract-wrap:b7be6d28 */
