/** Registration of one Pf revision task into the team backlog (design §9). Pf and the store are injected for tests. */
import { PlanningError } from "./contracts.js";
import { revisionTaskRequirements, revisionSceneName } from "./revision-task-body.js";
import { admitRevisionRegistration, planRevisionWriteback } from "./revision-writeback.js";
import type { PfRevisionTask, PfRevisionTaskDetail, RevisionTaskPatch } from "./revision-task-schema.js";
import type { RevisionRegistration } from "./revision-import-store.js";

export interface RevisionPf {
  revisionTask(projectId: string, taskId: string): Promise<PfRevisionTaskDetail>;
  updateRevisionTask(projectId: string, taskId: string, patch: RevisionTaskPatch): Promise<PfRevisionTask>;
}
export interface RevisionStore {
  register(teamId: string, projectId: string, pfTaskId: string, actor: string, input: RevisionRegistration, now: Date,
    membershipFreeAssignee?: string): Promise<{ id: string; created: boolean }>;
}
export interface RevisionBacklogInput { assigneeId: string; deadline: string; estimatedMinutes: number; note: string }
export interface RevisionTarget { teamId: string; projectId: string; taskId: string; actor: string; membershipFreeAssignee?: string }
/** `applied`: written to Pf; `skipped`: nothing to write; `failed`: the Actio task stays, Pf was not updated. */
export type RevisionWriteback = { state: "applied" | "skipped" } | { state: "failed"; message: string };
export interface RevisionBacklogResult { id: string; created: boolean; writeback: RevisionWriteback }

/** Pf could not be read before the registration; nothing was registered. */
export class RevisionRereadError extends Error {}

export const revisionImagePath = (target: Pick<RevisionTarget, "teamId" | "projectId" | "taskId">, shotId: string): string =>
  `/api/teams/${encodeURIComponent(target.teamId)}/planning/praeforma/projects/${encodeURIComponent(target.projectId)}`
  + `/revision-tasks/${encodeURIComponent(target.taskId)}/images/${encodeURIComponent(shotId)}`;

export async function registerRevisionBacklog(pf: RevisionPf, store: RevisionStore, target: RevisionTarget,
  input: RevisionBacklogInput, now: Date): Promise<RevisionBacklogResult> {
  // AT-PFR-2: read again right before registering; the revision read here is the one written back (AT-PFR-4).
  let detail: PfRevisionTaskDetail;
  try { detail = await pf.revisionTask(target.projectId, target.taskId); }
  catch { throw new RevisionRereadError("登録前の Pf 仕様修正タスクの再確認に失敗しました"); }
  const refusal = admitRevisionRegistration(detail.task);
  if (refusal) throw new PlanningError(refusal, 409);
  // AT-PFR-3: assignee, deadline and estimate come from the person registering; Actio does not choose them.
  const registration = await store.register(target.teamId, target.projectId, target.taskId, target.actor, {
    assigneeId: input.assigneeId, deadline: input.deadline, estimatedMinutes: input.estimatedMinutes,
    title: detail.task.title,
    description: `Pf 仕様修正タスク: ${revisionSceneName(detail)} への指摘 ${detail.payload.annotations.length} 件`,
    requirements: revisionTaskRequirements(detail, input.note, shotId => revisionImagePath(target, shotId)),
  }, now, target.membershipFreeAssignee);
  const patch = planRevisionWriteback(detail.task, registration.id);
  if (!patch) return { ...registration, writeback: { state: "skipped" } };
  try {
    await pf.updateRevisionTask(target.projectId, target.taskId, patch);
    return { ...registration, writeback: { state: "applied" } };
  } catch {
    // AT-PFR-4: a failed write-back (409 included) never undoes the registration.
    return { ...registration, writeback: { state: "failed", message: "Pf への反映に失敗しました。Pf の画面で対応中にしてください" } };
  }
}
