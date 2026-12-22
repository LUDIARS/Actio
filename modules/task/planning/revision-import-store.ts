/** Backlog registration of Pf revision tasks (design §9 AT-PFR-1, AT-PFR-3). One implementation for SQLite and PostgreSQL. */
import { randomUUID } from "node:crypto";
import { all, exec, one, type GateDatabase } from "../sprint-gates/query.js";
import { PlanningError } from "./contracts.js";
import { alignExecutorWithAssignee } from "../team/ai-assignee-executor.js";

export const REVISION_SOURCE = "praeforma-revision";
export const revisionSourceRef = (teamId: string, projectId: string, taskId: string): string => `${teamId}:${projectId}:${taskId}`;

export interface RegisteredRevisionTask { pfTaskId: string; id: string; status: string }
export interface RevisionRegistration {
  assigneeId: string; deadline: string; estimatedMinutes: number;
  title: string; description: string; requirements: string;
}

export class RevisionImportStore {
  constructor(private readonly db: GateDatabase) {}

  /** Actio tasks already registered for the given Pf tasks of one project. */
  registered(teamId: string, projectId: string, pfTaskIds: readonly string[]): Promise<RegisteredRevisionTask[]> {
    const refs = [...new Set(pfTaskIds)].map(taskId => revisionSourceRef(teamId, projectId, taskId));
    if (refs.length === 0) return Promise.resolve([]);
    const prefix = revisionSourceRef(teamId, projectId, "");
    return this.db.transaction(teamId, function* () {
      const rows = yield* all<{ id: string; status: string; sourceRef: string }>(`SELECT id, status, source_ref AS sourceRef FROM tasks
        WHERE source = ? AND source_ref IN (${refs.map(() => "?").join(", ")})`, REVISION_SOURCE, ...refs);
      return rows.map(row => ({ pfTaskId: row.sourceRef.slice(prefix.length), id: row.id, status: row.status }));
    }, { lockTasks: false });
  }

  /**
   * AT-PFR-1: `source_ref` is the idempotency key; a second registration of the same Pf task returns the existing id.
   * PostgreSQL takes an advisory lock on the key before looking, so two concurrent registrations cannot both insert.
   * `membershipFreeAssignee`: the verified local owner (same rule as POST /api/tasks and the spec import).
   */
  register(teamId: string, projectId: string, pfTaskId: string, actor: string, input: RevisionRegistration, now: Date,
    membershipFreeAssignee?: string): Promise<{ id: string; created: boolean }> {
    const db = this.db;
    const reference = revisionSourceRef(teamId, projectId, pfTaskId);
    return db.transaction(teamId, function* () {
      if (db.keyLockSql) yield* exec(db.keyLockSql, `${REVISION_SOURCE}:${reference}`);
      const existing = yield* one<{ id: string }>("SELECT id FROM tasks WHERE source = ? AND source_ref = ?", REVISION_SOURCE, reference);
      if (existing) return { id: existing.id, created: false };
      const ownerAssigned = membershipFreeAssignee !== undefined && input.assigneeId === membershipFreeAssignee;
      if (!ownerAssigned && !(yield* one("SELECT 1 FROM team_members WHERE team_id = ? AND user_id = ?", teamId, input.assigneeId)))
        throw new PlanningError("チームの担当者を指定してください", 400);
      const executor = alignExecutorWithAssignee({
        assigneeId: input.assigneeId, previousAssigneeId: null,
        executor: { executorType: "human", aiExecutor: null }, requested: { executorType: undefined, aiExecutor: undefined },
      }).value;
      const id = randomUUID();
      const timestamp = db.timestamp(now);
      yield* exec(`INSERT INTO tasks(id, owner_id, assignee_id, project_id, team_id, lane,
        title, description, requirements, status, priority, deadline, estimated_minutes, source, source_ref,
        creator_type, kind, created_at, updated_at, executor_type, ai_executor)
        VALUES (?, ?, ?, ?, ?, 'backlog', ?, ?, ?, 'open', 'medium', ?, ?, ?, ?, 'human', 'task', ?, ?, ?, ?)`,
        id, actor, input.assigneeId, `pf:${projectId}`, teamId, input.title, input.description, input.requirements,
        db.timestamp(new Date(input.deadline)), input.estimatedMinutes, REVISION_SOURCE, reference, timestamp, timestamp,
        executor.executorType, executor.aiExecutor);
      return { id, created: true };
    }, { lockTasks: false });
  }
}
