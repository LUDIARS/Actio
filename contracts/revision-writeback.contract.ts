type Task = { status: string; revision: number; externalRef: string | null };
type Patch = { expectedRevision: number; status?: string; externalRef: string; assignee?: unknown } | null;

export default {
  post(result: Patch, task: Task, actioTaskId: string): true | string {
    const ref = `actio:${actioTaskId}`;
    if (task.status === "open") {
      return (result?.status === "in_progress" && result.externalRef === ref && result.expectedRevision === task.revision && result.assignee === undefined)
        || "an open task is taken with in_progress and the Actio reference";
    }
    if (task.status === "in_progress") {
      if (task.externalRef === ref) return result === null || "an already linked task is not written again";
      return (result !== null && result.status === undefined && result.assignee === undefined && result.externalRef === ref && result.expectedRevision === task.revision)
        || "a task already in progress only receives the Actio reference";
    }
    return result === null || "a closed task is never written back";
  },
};
