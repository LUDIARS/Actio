type Detail = { task: { id: string; projectId: string }; payload: { annotations: unknown[] } };

export default {
  post(result: Detail, _raw: unknown, projectId: string, taskId: string): true | string {
    return (result.task.projectId === projectId && result.task.id === taskId && Array.isArray(result.payload.annotations))
      || "a parsed revision task belongs to the requested project and task";
  },
};
