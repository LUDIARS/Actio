type Sprint = { id: string; endsOn: string };
type Task = { id: string; sprintId: string | null; status: string; deadline: number | null };
type Impact = { projectedEndsOn: string | null; overdueTaskIds: string[] };

export default {
  post(result: Impact, sprint: Sprint, tasks: Task[]): true | string {
    const cutoff = Date.parse(result.projectedEndsOn ?? sprint.endsOn) / 1000;
    const expected = tasks.filter(({ sprintId, status, deadline }) => sprintId === sprint.id
      && status !== "done" && status !== "cancelled" && typeof deadline === "number"
      && Number.isSafeInteger(deadline) && deadline >= -62135596800
      && deadline <= 253402300799 && deadline < cutoff).map(({ id }) => id);
    return JSON.stringify(result.overdueTaskIds) === JSON.stringify(expected)
      || "only pending tasks with valid second-based deadlines before the cutoff are overdue";
  },
};
