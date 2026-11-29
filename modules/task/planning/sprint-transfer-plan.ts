import { all, type Program } from "../sprint-gates/query.js";
import { PlanningError, type Sprint } from "./contracts.js";

type SprintPeriod = Pick<Sprint, "id" | "status" | "startsOn" | "endsOn">;
type TaskRef = { id: string; teamId: string | null };
type SprintLink = { sprintId: string; nextSprintId: string | null };

export interface TransferIds {
  sprintIds: string[];
  taskIds: string[];
  groupIds: string[];
}

export function* planSprintTransfer(from: string, to: string, sprints: SprintPeriod[]): Program<TransferIds> {
  const sprintIds = sprints.map(sprint => sprint.id);
  if (!sprintIds.length) return { sprintIds, taskIds: [], groupIds: [] };
  const selected = new Set(sprintIds);

  const destination = yield* all<SprintPeriod>(`SELECT id, status, starts_on AS startsOn, ends_on AS endsOn
    FROM sprints WHERE team_id=? AND status <> 'closed'`, to);
  if (sprints.some(sprint => sprint.status !== "closed" &&
    destination.some(other => other.startsOn <= sprint.endsOn && sprint.startsOn <= other.endsOn))) {
    throw new PlanningError("移管先に期間が重なるスプリントがあります");
  }
  const runs = yield* all<SprintLink>(`SELECT sprint_id AS sprintId, next_sprint_id AS nextSprintId
    FROM autonomous_sprint_runs WHERE team_id=?`, from);
  if (runs.some(run => selected.has(run.sprintId) || (run.nextSprintId !== null && selected.has(run.nextSprintId)))) {
    throw new PlanningError("先に自律スプリントの実行を解除してください");
  }
  const gates = yield* all<SprintLink>(`SELECT sprint_id AS sprintId, next_sprint_id AS nextSprintId
    FROM sprint_gates WHERE team_id=? AND next_sprint_id IS NOT NULL`, from);
  if (gates.some(gate => gate.nextSprintId !== null && selected.has(gate.sprintId) !== selected.has(gate.nextSprintId))) {
    throw new PlanningError("現スプリントと次スプリントを同じチームに残してください");
  }

  const taskIds = new Set<string>();
  const groupIds = new Set<string>();
  for (const sprintId of sprintIds) {
    const tasks = yield* all<TaskRef>("SELECT id, team_id AS teamId FROM tasks WHERE sprint_id=?", sprintId);
    for (const task of tasks) {
      if (task.teamId !== from) throw new PlanningError("スプリントの所属とタスクのチームが一致しません");
      taskIds.add(task.id);
    }
    const groups = yield* all<TaskRef>(`SELECT DISTINCT g.id, g.team_id AS teamId FROM backlog_groups g
      JOIN backlog_placements p ON p.group_id=g.id JOIN tasks t ON t.id=p.task_id WHERE t.sprint_id=?`, sprintId);
    for (const group of groups) {
      if (group.teamId !== from) throw new PlanningError("タスクとグループのチームが一致しません");
      groupIds.add(group.id);
    }
  }

  for (const groupId of groupIds) {
    const members = yield* all<{ taskId: string }>("SELECT task_id AS taskId FROM backlog_placements WHERE group_id=?", groupId);
    if (members.some(member => !taskIds.has(member.taskId))) {
      throw new PlanningError(`移管対象外のタスクがグループに含まれています (${groupId})`);
    }
  }
  return { sprintIds, taskIds: [...taskIds].sort(), groupIds: [...groupIds].sort() };
}
