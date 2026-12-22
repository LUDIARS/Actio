type Task = { status: string };

export default {
  post(result: string | null, task: Task): true | string {
    const closed = task.status === "resolved" || task.status === "rejected";
    return (result !== null) === closed || "only resolved or rejected revision tasks are refused";
  },
};
